"""BVG tests. Default suite is self-contained; --capture adds real-buffer fault injection."""
import argparse
import json
from pathlib import Path
import tempfile
import unittest
import numpy as np
from black_visual_guardian import Guardian, PROFILE
from visual_guardian_report import ledger, digest
from visual_guardian_advanced import temporal_metrics, scale_metrics, pacing_metrics, periodic_residual, pacing_forensics, fixed_pose_hashes

PROFILE_DATA=json.loads(PROFILE.read_text())
CAPTURE=None

class Core(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name)
        self.g=Guardian(self.root,PROFILE_DATA,64,32)
        self.addCleanup(self.g.cache.clear)

    def test_fused_timing_accounts_for_geometry(self):
        passes={"timing.csv":["geometry_ns","resolve_ns"],"glass.csv":["raster_ns","resolve_ns","planar_ns"],"display.csv":["filmic_ns"],"visibility.csv":["visibility_ns"],"axis.csv":["assign_ns"]}
        for filename,cols in passes.items():
            (self.root/filename).write_text("frame,"+",".join(cols)+"\n"+"".join(str(i)+","+ ",".join(["100000"]*len(cols))+"\n" for i in range(80)))
        (self.root/"resources.csv").write_text("frame,axis_allocations\n"+"".join(f"{i},2\n" for i in range(80)))
        e=self.root/"emission.csv"
        e.write_text("frame,raster_ns,mode\n"+"".join(f"{i},0,fused\n" for i in range(80)))
        self.g.timing()
        m=next(x for x in self.g.results if x["id"]=="BVG-PERF-001")
        self.assertAlmostEqual(m["measured"],.8)
        queue=self.root/"queue_timing.csv"
        queue.write_text("frame,queue_ns\n"+"".join(f"{i},300000\n" for i in range(80)))
        self.g.timing()
        m=next(x for x in reversed(self.g.results) if x["id"]=="BVG-PERF-001")
        self.assertAlmostEqual(m["measured"],1.1)
        queue.unlink()
        rb=self.root/"readback.csv"
        rb.write_text("frame,mode,copy_bytes,gpu_ns,submit_wait_cpu_ns\n"+"".join(f"{i},none,0,0,100000\n" for i in range(79))+"79,full,4096,10000,100000\n")
        self.g.timing()
        m=next(x for x in reversed(self.g.results) if x["id"]=="BVG-PERF-002")
        self.assertEqual(m["readback_diagnostics"]["total_copy_bytes"],4096)
        rb.write_text(rb.read_text().replace("79,full,4096,10000","79,full,4096,0"))
        with self.assertRaises(ValueError):self.g.timing()
        rb.unlink()

        e.write_text("frame,raster_ns,mode\n"+"".join(f"{i},0,separate\n" for i in range(80)))
        with self.assertRaises(ValueError):self.g.timing()
        e.write_text("frame,raster_ns,mode\n"+"".join(f"{i},100000,fused\n" for i in range(80)))
        with self.assertRaises(ValueError):self.g.timing()

    def test_pitched_readback_and_invalid_size(self):
        a=np.arange(32*256,dtype=np.uint8).reshape(32,256)
        (self.root/"plane.raw").write_bytes(a.tobytes())
        x=self.g.array("plane.raw","u1",1)
        np.testing.assert_array_equal(x[:,:,0],a[:,:64])
        del x
        (self.root/"truncated.raw").write_bytes(b"bad")
        with self.assertRaises(ValueError):
            self.g.array("truncated.raw","u1",1)

    def test_localization_and_fail_status(self):
        m=np.zeros((32,64),bool);m[4:8,5:10]=True
        self.g.require("TEST","geometry",m)
        r=self.g.results[-1]
        self.assertEqual((r["status"],r["affected_pixels"],r["bbox_xyxy"]),("FAIL",20,[5,4,10,8]))
        self.g.require("TEST2","geometry",m,allowed=20)
        self.assertEqual(self.g.results[-1]["status"],"PASS")

    def test_nonfinite_metric_fails(self):
        self.g.metric("TEST","HDR",float("nan"),high=1)
        self.assertEqual(self.g.results[-1]["status"],"FAIL")
        self.assertIsNone(self.g.results[-1]["measured"])

    def test_missing_inputs_fail_closed(self):
        r=self.g.run()
        self.assertTrue(r)
        self.assertTrue(all(x["status"]=="FAIL" for x in r))
        self.assertTrue(all(x["id"].startswith("BVG-INPUT-") for x in r))

    def test_region_bounds(self):
        m=self.g.region_mask("floor")
        self.assertEqual(m.shape,(32,64))
        self.assertGreater(m.sum(),0)
        self.assertLess(m.sum(),m.size)

    def test_camera_wrong_pose_rejected(self):
        c=np.zeros((48,4),"<f4")
        c[4]=[1,-.12,1/64,1/32]
        c[0,:3]=PROFILE_DATA["camera_eye"]
        c[3,:3]=PROFILE_DATA["camera_forward"]
        c.tofile(self.root/"camera.raw")
        self.g.camera()
        c[0,0]+=1
        c.tofile(self.root/"camera.raw")
        with self.assertRaises(ValueError): self.g.camera()


class Advanced(unittest.TestCase):
    def test_host_stage_telemetry(self):
        from visual_guardian_advanced import host_capture_diagnostics
        with tempfile.TemporaryDirectory() as d:
            root=Path(d);(root/"motion").mkdir()
            (root/"motion/64_hdr.raw").write_bytes(b"test")
            log=root/"host_capture.csv"
            log.write_text("frame,bytes,host_read_write_ns\n"+"".join(f"{i},{4 if i==64 else 0},1000\n" for i in range(80)))
            with self.assertRaises(ValueError):host_capture_diagnostics(root)
            f=root/"host_flush.csv";f.write_text("files,bytes,cpu_ns\n1,4,10000\n")
            self.assertEqual(host_capture_diagnostics(root)["bytes"],4)
            f.write_text("files,bytes,cpu_ns\n1,3,10000\n")
            with self.assertRaises(ValueError):host_capture_diagnostics(root)

    def test_strict_fixed_pose_hashes(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            for i in range(72,80):
                for suffix in ("display","hdr","visibility"):
                    (root/f"{i}_{suffix}.raw").write_bytes(b"same")
            self.assertEqual(sum(len(v)-1 for v in fixed_pose_hashes(root).values()),0)
            (root/"75_hdr.raw").write_bytes(b"tiny difference")
            q=fixed_pose_hashes(root)
            self.assertEqual(sum(len(v)-1 for v in q.values()),1)
            self.assertIn([75],q["hdr"].values())

    def test_repeatable_static_frame(self):
        a=np.full((16,24,3),120,dtype=np.uint8)
        m,mask=temporal_metrics([a]*8,1)
        self.assertEqual(m["changed_fraction"],0)
        self.assertFalse(mask.any())

    def test_flicker_on_single_frame(self):
        a=np.zeros((16,24,3),np.uint8); b=a.copy();b[3:7,5:9]=80
        m,mask=temporal_metrics([a,a,b,a],1)
        self.assertEqual(mask.sum(),16)
        self.assertEqual(m["peak_delta"],80)

    def test_reject_invalid_temporal_input(self):
        a=np.zeros((16,24,3))
        with self.assertRaises(ValueError):temporal_metrics([a],1)
        with self.assertRaises(ValueError):temporal_metrics([a,a+np.nan],1)
        with self.assertRaises(ValueError):temporal_metrics([a,a[:3]],1)

    def test_resolution_identity(self):
        a=(np.arange(12*8,dtype=np.uint8)//2).reshape(8,12,1)
        up=lambda x,n:np.repeat(np.repeat(x,n,0),n,1)
        m,mask=scale_metrics(up(a,2),up(a,3))
        self.assertEqual(m["all_mae"],0)
        self.assertFalse(mask.any())

    def test_resolution_dependent_shading_fault(self):
        a=np.full((16,24,3),60,np.uint8)
        b=np.full((24,36,3),90,np.uint8)
        m,mask=scale_metrics(a,b)
        self.assertEqual(m["smooth_bad_fraction"],1)
        self.assertTrue(mask.all())

    def test_correlated_vs_local_pacing(self):
        a=np.ones(48);b=np.ones(48);c=np.ones(48)
        a[4]=b[4]=c[4]=3
        a[12]=4
        r=pacing_forensics({"a":a,"b":b,"c":c})
        self.assertEqual([x["frame"] for x in r["events"]],[28,36])
        self.assertEqual([x["classification"] for x in r["events"]],["correlated_multi_pass","localized_or_mixed"])
        with self.assertRaises(ValueError):pacing_forensics({"a":a,"b":b*0})

    def test_performance_spike(self):
        a=np.full(48,5.);a[20]=50
        m=pacing_metrics(a)
        self.assertEqual(m["median_ms"],5)
        self.assertGreater(m["p99_over_median"],1.5)
        self.assertEqual(m["spikes_over_2x"],1)

    def test_ledger_distinguishes_regressions_and_recovery(self):
        def report(rows):
            return {"profile":"p","resolution":"720p","checks":[{"id":k,"status":v,"requirement":r} for k,v,r in rows]}
        old=report([("A","PASS",1),("B","FAIL",1),("C","FAIL",1),("D","PASS",1),("E","PASS",1)])
        new=report([("A","FAIL",1),("B","PASS",1),("C","FAIL",1),("D","PASS",2),("F","PASS",1)])
        d=ledger(new,old)
        self.assertEqual(d["regressions"],["A"])
        self.assertEqual(d["recoveries"],["B"])
        self.assertEqual(d["persistent_failures"],["C"])
        self.assertEqual(d["changed_requirements"],["D"])
        self.assertEqual(d["not_retested"],["E"])
        self.assertEqual(d["new_checks"],["F"])

    def test_stripes_not_linear_gradient(self):
        a=np.broadcast_to(np.arange(32,dtype=float)[:,None],(32,32))
        self.assertAlmostEqual(periodic_residual(a),0)
        self.assertGreater(periodic_residual(a+30*(np.arange(32)[:,None]%2)),50)

class MutationGuardian(Guardian):
    """Copy only the altered arrays, never mutate on-disk evidence."""
    def __init__(self,root,mutation=None):
        super().__init__(root,PROFILE_DATA,1280,720)
        self.mutation=mutation
        self.changed={}
    def array(self,name,dtype,channels,width=None,height=None,packed=False):
        a=super().array(name,dtype,channels,width,height,packed)
        if self.mutation and name==self.mutation[0]:
            if name not in self.changed:
                a=np.array(a)
                self.mutation[1](a)
                self.changed[name]=a
            return self.changed[name]
        return a

class Native(unittest.TestCase):
    def setUp(self):
        if CAPTURE is None: self.skipTest("native replay requires --capture")

    def check_mutation(self,group,file,modify,expected):
        a=MutationGuardian(CAPTURE,(file,modify))
        getattr(a,group)()
        found={x["id"] for x in a.results if x["status"]=="FAIL"}
        self.assertIn(expected,found,(expected,found))

    def test_native_clean_invariants(self):
        g=MutationGuardian(CAPTURE)
        r=g.run()
        failures={x["id"] for x in r if x["status"]=="FAIL"}
        old={"BVG-LIT-001","BVG-LIT-002","BVG-REF-002","BVG-DSP-002","BVG-PERF-001","BVG-PERF-002"}
        lighting={"BVG-LFX-%03d"%i for i in range(1,9)}
        self.assertEqual(failures,old|lighting)
        self.assertTrue(all(c["kind"]=="lighting_review" for c in g.results if c["id"] in lighting))

    def test_flipped_normals(self):
        def flip(a): a[100:250,100:400,:3]*=-1
        self.check_mutation("geometry","plane1.raw",flip,"BVG-GEO-005")

    def test_nonfinite_hdr(self):
        def fault(a): a[60,60,0]=np.nan
        self.check_mutation("geometry","plane3.raw",fault,"BVG-HDR-001")

    def test_invalid_depth(self):
        def fault(a): a[60,60,0]=-1
        self.check_mutation("geometry","plane2.raw",fault,"BVG-GEO-001")

    def test_shadow_acne(self):
        def fault(a): a[605:633:2,193:294,:3]=0
        self.check_mutation("shadows","visibility.raw",fault,"BVG-SHD-002")

    def test_shadow_atlas_clear(self):
        def fault(a): a[:]=1
        self.check_mutation("shadows","shadow_depth.raw",fault,"BVG-SHD-005A")

    def test_black_gi(self):
        def fault(a): a[:,:,:3]=0
        self.check_mutation("illumination","plane3.raw",fault,"BVG-GI-001")

    def test_missing_emission(self):
        def fault(a): a[:,:,:3]=0
        self.check_mutation("illumination","emission.raw",fault,"BVG-EMI-003")

    def test_missing_foliage_tags(self):
        def fault(a): a[:,:,3]=np.minimum(a[:,:,3],1)
        self.check_mutation("illumination","emission.raw",fault,"BVG-FOL-001")

    def test_gray_atmosphere(self):
        def fault(a): a[:,:,:3]=a[:,:,0,None]
        self.check_mutation("illumination","glass_hdr.raw",fault,"BVG-ATM-001-left_window")

    def test_glass_missing(self):
        def fault(a): a[:]=1
        self.check_mutation("glass","glass_depth.raw",fault,"BVG-GLS-006")

    def test_glass_leakage(self):
        def fault(a): a[600:620,500:530,:3]+=.25
        self.check_mutation("glass","glass_hdr.raw",fault,"BVG-GLS-003")

    def test_glass_optical_corruption(self):
        def fault(a): a[:,:,:3]*=1.2
        self.check_mutation("planar_oracle","glass_hdr.raw",fault,"BVG-OPT-003")

    def test_display_clipping(self):
        def fault(a): a[:,:,:3]=255
        self.check_mutation("display","display.raw",fault,"BVG-DSP-002")

    def test_reference_material_regression(self):
        def fault(a): a[10:20,10:20,0]^=255
        g=MutationGuardian(CAPTURE,("plane0.raw",fault))
        g.compare(CAPTURE)
        self.assertIn("BVG-REG-001",{x["id"] for x in g.results if x["status"]=="FAIL"})

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--capture",type=Path)
    args=p.parse_args()
    CAPTURE=args.capture
    if CAPTURE is not None and not CAPTURE.is_dir(): p.error("capture missing")
    suite=unittest.TestSuite()
    suite.addTests(unittest.defaultTestLoader.loadTestsFromTestCase(Core))
    suite.addTests(unittest.defaultTestLoader.loadTestsFromTestCase(Advanced))
    if CAPTURE: suite.addTests(unittest.defaultTestLoader.loadTestsFromTestCase(Native))
    result=unittest.TextTestRunner(verbosity=2).run(suite)
    raise SystemExit(not result.wasSuccessful())
