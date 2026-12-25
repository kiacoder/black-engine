"""Self-contained tests for BVG standalone modules. No engine assets or GPU."""
import copy
import json
import io
from contextlib import redirect_stdout, redirect_stderr
from unittest.mock import patch
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import numpy as np
from bvg_oracle import scene,render,intersect
from bvg_lab import experiment,random_scene,minimize
from bvg_asset_audit import triangle_metrics
from bvg_xray import ray_hits
from bvg_experiments import frontier,reproject,compare_reference,locate
from bvg_native_motion import reprojection
from bvg_native_oracle import brdf,point_visibility
from bvg_bisect import bisect

class Standalone(unittest.TestCase):
    def test_sun_page_domain(self):
        from verify_bvg_sun_atlas import inside,receiver_positions
        q=np.array([[-1,1,0,1],[1,0,.5,1],[0,-1,.5,1],[0,0,1,1],[0,0,1.001,1]])
        self.assertEqual(inside(q).tolist(),[True,False,False,True,False])
        cam=np.array([[0,0,0,0],[1,0,0,0],[0,1,0,0],[0,0,1,0],[1,-.1,.5,.5]])
        d=np.full((2,2),.9)
        pos=receiver_positions(cam,d)
        np.testing.assert_allclose(pos[...,2],1.)
        np.testing.assert_allclose(pos[0,0,:2],[-.5,-.5])
        np.testing.assert_allclose(pos[1,1,:2],[.5,.5])

    def test_ray_sphere_analytic(self):
        s={"spheres":[{"center":[0,0,3],"radius":1}]}
        t,i=intersect(s,np.array([[0.,0.,0.],[0,2,0],[0,0,3]]),np.array([[0.,0.,1.]]*3))
        np.testing.assert_allclose(t[[0,2]],[2,1])
        self.assertEqual(i.tolist(),[0,-1,0])

    def test_oracle_determinism(self):
        a=render(scene(),24,16,4,1,7);b=render(scene(),24,16,4,1,7)
        for k in a:np.testing.assert_array_equal(a[k],b[k])
        self.assertGreater(a["indirect"].max(),0)
        self.assertTrue(np.all(a["stderr"]>=0))

    def test_metamorphic_clean(self):
        self.assertTrue(all(x["pass"] for x in experiment(random_scene(104),104)))

    def test_mutation_and_minimize(self):
        s=random_scene(100)
        bad=[r for r in experiment(s,100,"nonlinear") if not r["pass"]]
        self.assertIn("LAB-LINEAR",[x["id"] for x in bad])
        m=minimize(s,"LAB-LINEAR",100,"nonlinear")
        self.assertLessEqual(len(m["spheres"]),len(s["spheres"]))
        self.assertFalse(next(x for x in experiment(m,100,"nonlinear") if x["id"]=="LAB-LINEAR")["pass"])

    def test_triangle_picker(self):
        p=np.array([[0.,0.,2.],[1,0,2],[0,1,2]])
        t,u,v,m=ray_hits(p,np.array([[0,1,2]]),np.array([.25,.25,0]),np.array([0,0,1.]))
        self.assertTrue(m[0]);np.testing.assert_allclose([t[0],u[0],v[0]],[2,.25,.25])

    def test_uv_metrics(self):
        p=np.array([[0.,0.,0.],[1,0,0],[0,1,0]]);i=np.array([[0,1,2]])
        a=triangle_metrics(p,i,p[:,:2],[128,128])
        self.assertEqual(a["degenerate"],0);self.assertAlmostEqual(a["uv_anisotropy_max"],1)
        b=triangle_metrics(p,i,p[:,:2],[128,16])
        self.assertAlmostEqual(b["uv_anisotropy_max"],8)
        q=triangle_metrics(p,i,np.zeros((3,2)))
        self.assertEqual(q["zero_uv_area"],1);self.assertEqual(q["constant_uv_triangles"],1);self.assertEqual(q["collinear_nonconstant_uv_triangles"],0)
        q=triangle_metrics(p,i,np.array([[0,0],[.5,0],[1,0]]))
        self.assertEqual(q["constant_uv_triangles"],0);self.assertEqual(q["collinear_nonconstant_uv_triangles"],1)

    def test_reference_detects_fault(self):
        with tempfile.TemporaryDirectory() as d:
            a=Path(d)/"a.npz";b=Path(d)/"b.npz";x=np.full((8,8,3),.3)
            np.savez(a,hdr=x,stderr=np.zeros_like(x));np.savez(b,hdr=x)
            self.assertTrue(compare_reference(a,b)["passed"])
            np.savez(b,hdr=x*2)
            self.assertFalse(compare_reference(a,b)["passed"])

    def test_analytic_reprojection_identity(self):
        s=scene();a=render(s,48,32,4,0)
        m,mask=reproject(a,s,a,s)
        self.assertGreater(m["matched_fraction"],.2);self.assertFalse(mask.any())

    def test_native_motion_fault(self):
        w,h=32,24;c=np.zeros((48,4));c[1,:3]=[1,0,0];c[2,:3]=[0,1,0];c[3,:3]=[0,0,1];c[4,2:]=[1/w,1/h]
        hdr=np.ones((h,w,4));hdr[:,:,3]=3
        n=np.zeros((h,w,4));n[:,:,2]=-1;n[:,:,3]=.9
        a={"hdr":hdr,"normal":n,"material":np.zeros((h,w,4))}
        m,mask=reprojection(a,a,c,c);self.assertFalse(mask.any())
        b={k:v.copy() for k,v in a.items()};b["hdr"][4:12,5:14,:3]=4
        m,mask=reprojection(a,b,c,c)
        self.assertEqual(mask.sum(),72);self.assertGreater(m["bad_fraction"],.05)

    def test_brdf_black_and_reciprocity(self):
        base=np.array([[.4,.5,.6]]);n=np.array([[0.,0.,1.]])
        v=np.array([[0.,.6,.8]]);l=np.array([[.8,0.,.6]])
        m=np.array([.1]);r=np.array([.6]);incoming=np.ones(3)
        a=brdf(base,m,n,r,v,l,incoming)/.6;b=brdf(base,m,n,r,l,v,incoming)/.8
        np.testing.assert_allclose(a,b,rtol=1e-12)
        self.assertTrue(np.all(brdf(base,m,n,r,v,-l,incoming)==0))

    def test_stable_quad_position_difference(self):
        # Both pixel parities, including very small rational depth changes.
        rng=np.random.default_rng(20261202)
        a,b=1.00012,-.1200144
        z=rng.uniform(.8,.9998,10000)
        other=np.clip(z+rng.uniform(-.0001,.0001,len(z)),.75,.9999)
        ray=rng.uniform(-1,1,(len(z),3));step=np.array([.0013,0.,0.])
        for sign in (-1,1):
            d=b/(z-a);neighbor=b/(other-a)
            delta=-d*(other-z)/(other-a)*sign
            expected=sign*((ray+sign*step)*neighbor[:,None]-ray*d[:,None])
            stable=ray*delta[:,None]+step*(d+sign*delta)[:,None]
            np.testing.assert_allclose(stable,expected,rtol=1e-10,atol=1e-10)

    def test_grazing_receiver_shadow_regularization(self):
        # Nearly tangent receiver: no unbounded slope or discontinuous
        # on/off correction. Keep stored depth away from the tap threshold.
        q=np.array([[0.,0.,2.]]*5)
        normals=np.array([[1.,0.,v] for v in (-1e-12,-1e-8,0.,1e-8,1e-12)])
        atlas=np.full((2080,3120),5/4.9*(1-.1/2)-.00035+.00001,np.float32)
        v,_=point_visibility(q,5,normals,atlas,0)
        np.testing.assert_allclose(v,1.)

    def test_one_sided_receiver_gradient(self):
        # Perspective plane with a far-side discontinuity; the opposite
        # neighbor is still on the same surface. Check both pixel parities.
        for sign in (-1,1):
            a,b=1.00012,-.1200144
            ray=np.array([.4,.15,1.]);step=np.array([.0012,0.,0.])
            z=4.;other=4.001*1.0;other_depth=a+b/other;depth=a+b/z
            alt=z*(other_depth-depth)/(other_depth-a)*sign
            expected=(ray*z-(ray-sign*step)*other)*sign
            stable=ray*alt+step*(z-sign*alt)
            np.testing.assert_allclose(stable,expected,rtol=1e-10,atol=1e-10)
            broken=10.
            self.assertGreater(abs(broken-z),max(.04,z*.025))
            self.assertLess(abs(alt),max(.04,z*.025))

    def test_metric_shadow_bias(self):
        # A 2cm-separated blocker must remain occluding at every depth,
        # while a 2mm self-intersection stays within the 5mm tolerance.
        radius=12.;a=np.ones((2080,3120),np.float32)
        gn=np.array([[0.,0.,1.]])
        for z in (1.,2.,4.,8.):
            q=np.array([[0.,0.,z]])
            for gap,expected in ((.002,1.),(.02,0.)):
                a[:]=radius/(radius-.1)*(1-.1/(z-gap))
                v,_=point_visibility(q,radius,gn,a,0,0,metric_bias=True)
                np.testing.assert_allclose(v,expected)
    def test_point_map_clear_blocked(self):
        q=np.array([[0.,0.,2.]]);gn=np.array([[0.,0.,1.]])
        a=np.ones((2080,3120),np.float32)
        v,_=point_visibility(q,5,gn,a,0);np.testing.assert_allclose(v,1)
        a[:]=0;v,_=point_visibility(q,5,gn,a,0);np.testing.assert_allclose(v,0)

    def test_frontier_protected_metrics(self):
        a=[{"id":"fast","costs":{"ms":3,"error":2},"protected_failures":[]},
           {"id":"quality","costs":{"ms":5,"error":1},"protected_failures":[]},
           {"id":"dominated","costs":{"ms":6,"error":3},"protected_failures":[]},
           {"id":"broken","costs":{"ms":1,"error":0},"protected_failures":["GEO"]}]
        r=frontier(a);self.assertEqual(r["pareto"],["fast","quality"]);self.assertEqual(r["rejected"],["broken"]);self.assertIn("dominated",r["dominated"])

    def test_report_localization(self):
        with tempfile.TemporaryDirectory() as d:
            paths=[]
            for i,v in enumerate(("PASS","FAIL","PASS")):
                p=Path(d)/f"{i}.json";p.write_text(json.dumps({"profile":"test","resolution":"720p","checks":[{"id":"A","status":v,"requirement":1}]}));paths.append(p)
            a=locate(paths,"A");self.assertEqual(len(a["transitions"]),2);self.assertEqual(a["first_observed_failure"],str(paths[1]))

    def test_git_bisect_disposable_repository(self):
        with tempfile.TemporaryDirectory() as d:
            repo=Path(d)/"repo";repo.mkdir()
            def git(*args):return subprocess.check_output(["git","-C",str(repo),*args],text=True,stderr=subprocess.STDOUT).strip()
            git("init","-q");git("config","user.email","bvg-fixture@example.invalid");git("config","user.name","BVG Fixture")
            commits=[]
            for i in range(5):
                (repo/"state.txt").write_text(str(i));git("add","state.txt");git("commit","-qm",f"fixture {i}");commits.append(git("rev-parse","HEAD"))
            before=git("rev-parse","HEAD")
            r=bisect(repo,commits[0],commits[-1],[sys.executable,"-c","from pathlib import Path;raise SystemExit(int(int(Path('state.txt').read_text())>=3))"],Path(d)/"result")
            self.assertEqual(r["first_bad"],commits[3]);self.assertEqual(git("rev-parse","HEAD"),before);self.assertEqual(git("status","--porcelain"),"")
            self.assertEqual(git("worktree","list","--porcelain").count("worktree "),1)

class CliProtocol(unittest.TestCase):
    def test_emit_json_codes(self):
        import bvg
        for passed,expected in ((True,0),(False,1)):
            with redirect_stdout(io.StringIO()) as stdout:
                rc=bvg.emit({"passed":passed})
            self.assertEqual(rc,expected)
            self.assertEqual(json.loads(stdout.getvalue()),{"passed":passed})

    def test_incomplete_and_verbose_stderr(self):
        import bvg
        args=["--verbose","frontier","unused"]
        with patch("pathlib.Path.read_text",side_effect=OSError("fixture failure")):
            with redirect_stdout(io.StringIO()) as stdout,redirect_stderr(io.StringIO()) as stderr:
                rc=bvg.main(args)
        self.assertEqual(rc,2)
        self.assertEqual(stdout.getvalue(),"")
        self.assertIn("DEBUG BVG: command=frontier",stderr.getvalue())
        self.assertIn("ERROR BVG: incomplete:",stderr.getvalue())

    def test_delegate_keeps_exit_protocol(self):
        import bvg
        with patch("bvg.subprocess.run",return_value=subprocess.CompletedProcess([],1)) as run:
            with redirect_stderr(io.StringIO()) as stderr:
                rc=bvg.main(["--verbose","check","fixture","--help"])
        self.assertEqual(rc,1)
        self.assertEqual(run.call_args.args[0][-2:],["fixture","--help"])
        self.assertIn("DEBUG BVG: delegate=check",stderr.getvalue())

if __name__=="__main__":unittest.main(verbosity=2)
