"""OpenUSD DQS qualification: rigid native and affine SDK-baked lanes."""
import argparse,json,math,shutil,struct,sys,tempfile
from pathlib import Path
from pxr import Gf,Usd,UsdGeom,UsdShade,UsdSkel,Vt,Sdf
from usd_mixed_native_tests import cube
from usd_skeletal_bake_tests import ROOT,BRIDGE,run,sha,glb_arrays,normal_matrix,direction,axis,norm
from geometry_cache_numeric_oracle import cache_glb_parity

def quat(angle,axis_):
    a=math.radians(angle)/2
    return Gf.Quatf(math.cos(a),Gf.Vec3f(axis_)*math.sin(a))
def fixture(path,affine=False):
    st=Usd.Stage.CreateNew(str(path));st.SetStartTimeCode(0);st.SetEndTimeCode(24);st.SetTimeCodesPerSecond(24)
    UsdGeom.SetStageUpAxis(st,UsdGeom.Tokens.y);UsdGeom.SetStageMetersPerUnit(st,1.)
    root=UsdSkel.Root.Define(st,"/Rig");sk=UsdSkel.Skeleton.Define(st,"/Rig/Skeleton")
    joints=["Base"]+["Base/J"+str(i) for i in range(1,8)]
    sk.CreateJointsAttr(joints)
    rests=[Gf.Matrix4d(1.)]+[Gf.Matrix4d(1.).SetTranslate(Gf.Vec3d(0,.15*i,0)) for i in range(1,8)]
    sk.CreateRestTransformsAttr(Vt.Matrix4dArray(rests));sk.CreateBindTransformsAttr(Vt.Matrix4dArray(rests))
    anim=UsdSkel.Animation.Define(st,"/Rig/Animation");anim.CreateJointsAttr(joints)
    for t,angles in ((0,[0]*8),(8,[25,-95,70,-40,95,-60,35,-20]),(16,[-35,100,-60,45,-80,60,-45,15]),(24,[15,-70,50,-25,70,-30,20,-10])):
        anim.CreateTranslationsAttr().Set(Vt.Vec3fArray([Gf.Vec3f(.02*t,0,0)]+[Gf.Vec3f(.05*math.sin(j+t*.1),.15*j,.02*math.cos(j+t*.1)) for j in range(1,8)]),t)
        anim.CreateRotationsAttr().Set(Vt.QuatfArray([quat(a,(0,1,0) if j%2==0 else (0,0,1)) for j,a in enumerate(angles)]),t)
        scale=[Gf.Vec3h(1) if not affine or j==0 else Gf.Vec3h(1+.02*j*(t/24),1-.013*j*(t/24),1+.01*j*(t/24)) for j in range(8)]
        anim.CreateScalesAttr().Set(Vt.Vec3hArray(scale),t)
    UsdSkel.BindingAPI.Apply(sk.GetPrim()).CreateAnimationSourceRel().SetTargets([anim.GetPath()])
    root.AddTranslateOp().Set(Gf.Vec3d(.1,.2,0))
    turn=root.AddRotateYOp();turn.Set(0.,0);turn.Set(42.,24)
    for name,method,offset in (("DQS","dualQuaternion",-.85),("LBS","classicLinear",.85)):
        mesh=cube(st,"/Rig/"+name)
        source=UsdSkel.BindingAPI.Apply(mesh.GetPrim())
        source.CreateSkeletonRel().SetTargets([sk.GetPath()]);source.CreateSkinningMethodAttr().Set(method)
        # Affine geometry bind is applied before both deformation methods.
        source.CreateGeomBindTransformAttr().Set(Gf.Matrix4d(1.05,.08,0,0, 0,.91,.06,0, 0,0,1.08,0, offset,.1,0,1))
        # Deliberately reorder the local palette; both 4- and 8-weight vertices.
        order=list(reversed(range(8)));source.CreateJointsAttr([joints[j] for j in order])
        ii=[];ww=[]
        for i in range(8):
            ids=[(i+j)%8 for j in range(8)]
            weights=([.30,.30,.15,.10,.05,.04,.03,.03] if i%2 else [.45,.30,.15,.10,0,0,0,0])
            ii.extend(order.index(j) for j in ids);ww.extend(weights)
        source.CreateJointIndicesPrimvar(False,8).Set(Vt.IntArray(ii));source.CreateJointWeightsPrimvar(False,8).Set(Vt.FloatArray(ww))
        pv=UsdGeom.PrimvarsAPI(mesh).CreatePrimvar("displayColor",Sdf.ValueTypeNames.Color3fArray,UsdGeom.Tokens.constant)
        pv.Set(Vt.Vec3fArray([Gf.Vec3f(.1,.6,.85) if name=="DQS" else Gf.Vec3f(.8,.3,.2)]))
        if name=="DQS":
            shape=UsdSkel.BlendShape.Define(st,"/Rig/Stretch");shape.CreatePointIndicesAttr([2,3,6,7])
            shape.CreateOffsetsAttr([(0,.15,0)]*4);shape.CreateNormalOffsetsAttr([(.08,.02,0)]*4)
            mid=shape.CreateInbetween("mid");mid.SetWeight(.4);mid.SetOffsets([(0,.04,.05)]*4);mid.SetNormalOffsets([(0,.01,.03)]*4)
            source.CreateBlendShapesAttr(["stretch"]);source.CreateBlendShapeTargetsRel().SetTargets([shape.GetPath()])
            anim.CreateBlendShapesAttr(["stretch"])
            for t,w in ((0,0),(12,.85),(24,.2)):anim.CreateBlendShapeWeightsAttr().Set(Vt.FloatArray([w]),t)
            ids=list(mesh.GetFaceVertexIndicesAttr().Get());base=list(mesh.GetNormalsAttr().Get())
            vals=[(base[j]+Gf.Vec3f(.12*((k//3)%3-1),.1*((k//3)%5-2),0)).GetNormalized() for k,j in enumerate(ids)]
            mesh.GetNormalsAttr().Clear()
            pv=UsdGeom.PrimvarsAPI(mesh).CreatePrimvar("normals",Sdf.ValueTypeNames.Normal3fArray,UsdGeom.Tokens.faceVarying)
            pv.Set(Vt.Vec3fArray(list(reversed(vals))));pv.SetIndices(Vt.IntArray(list(reversed(range(len(vals))))))
    st.GetRootLayer().Save()

def sdk_reference(stage,part,t,force_lbs=False,override=None,independent=False):
    cache=UsdSkel.Cache();root=UsdSkel.Root(stage.GetPrimAtPath("/Rig"));assert cache.Populate(root,Usd.PrimDefaultPredicate)
    p=stage.GetPrimAtPath(part);m=UsdGeom.Mesh(p);q=cache.GetSkinningQuery(p);api=UsdSkel.BindingAPI(p)
    sk=api.GetInheritedSkeleton();sq=cache.GetSkelQuery(sk);tc=Usd.TimeCode(t)
    joints=list(sq.GetJointOrder());local=list(api.GetJointsAttr().Get());mapped=[joints.index(j) for j in local]
    xf=[a.GetInverse()*b for a,b in zip(sk.GetBindTransformsAttr().Get(),sq.ComputeJointSkelTransforms(tc))]
    xforms=Vt.Matrix4dArray([xf[i] for i in mapped]);gb=q.GetGeomBindTransform(tc)
    ids,ws=q.ComputeVaryingJointInfluences(len(m.GetPointsAttr().Get()),tc);width=q.GetNumInfluencesPerComponent()
    pts=[Gf.Vec3d(v) for v in m.GetPointsAttr().Get(tc)];corners=list(m.GetFaceVertexIndicesAttr().Get(tc))
    pv=UsdGeom.PrimvarsAPI(p).GetPrimvar("normals");fv=bool(pv and pv.GetAttr().HasAuthoredValueOpinion())
    normals=[Gf.Vec3d(v) for v in (pv.ComputeFlattened(tc) if fv else m.GetNormalsAttr().Get(tc))]
    if part.endswith("/DQS"):
        sh=UsdSkel.BlendShape(stage.GetPrimAtPath("/Rig/Stretch"));w=float(override if override is not None else UsdSkel.Animation(stage.GetPrimAtPath("/Rig/Animation")).GetBlendShapeWeightsAttr().Get(tc)[0])
        entries=[(0.,Gf.Vec3d(0),Gf.Vec3d(0)),(.4,Gf.Vec3d(0,.04,.05),Gf.Vec3d(0,.01,.03)),(1.,Gf.Vec3d(0,.15,0),Gf.Vec3d(.08,.02,0))]
        lo,hi=entries[:2] if w<=.4 else entries[1:];u=(w-lo[0])/(hi[0]-lo[0]);dp=lo[1]*(1-u)+hi[1]*u;dn=lo[2]*(1-u)+hi[2]*u
        changed=set(sh.GetPointIndicesAttr().Get())
        for i in changed:pts[i]+=dp
        for c,i in enumerate(corners):
            if i in changed:normals[c]+=dn
    method="classicLinear" if force_lbs else str(q.GetSkinningMethod())
    sdk_p=Vt.Vec3fArray([Gf.Vec3f(v) for v in pts]);sdk_n=Vt.Vec3fArray([Gf.Vec3f(v) for v in normals])
    assert UsdSkel.SkinPoints(method,gb,xforms,ids,ws,width,sdk_p,True)
    ni=Vt.IntArray([ids[i*width+j] for i in corners for j in range(width)]) if fv else ids
    nw=Vt.FloatArray([ws[i*width+j] for i in corners for j in range(width)]) if fv else ws
    bn=normal_matrix(gb);jn=Vt.Matrix3dArray([normal_matrix(v) for v in xforms])
    assert UsdSkel.SkinNormals(method,bn,jn,ni,nw,width,sdk_n,True)
    world=UsdGeom.XformCache(tc).GetLocalToWorldTransform(sk.GetPrim());wn=normal_matrix(world)
    if independent and method=="dualQuaternion":
        # Separate Gf dual quaternion math over authored row-vector rigid transforms.
        dqs=[Gf.DualQuatd(x.ExtractRotationQuat(),x.ExtractTranslation()) for x in xforms]
        def blended(point):
            i0=point*width;pivot=max(range(width),key=lambda j:float(ws[i0+j]))
            ref=dqs[ids[i0+pivot]].GetReal();out=Gf.DualQuatd.GetZero()
            for j in range(width):
                d=dqs[ids[i0+j]];w=float(ws[i0+j])
                if Gf.Dot(d.GetReal(),ref)<0:w=-w
                out+=d*w
            return out.GetNormalized()
        independent_p=[blended(i).Transform(gb.Transform(v)) for i,v in enumerate(pts)]
        assert max(math.dist(a,b) for a,b in zip(independent_p,sdk_p))<5e-5
        independent_n=[Gf.Rotation(blended(i).GetReal()).TransformDir(direction(v,bn)) for i,v in zip(corners if fv else range(len(pts)),normals)]
        assert max(math.dist(norm(a),b) for a,b in zip(independent_n,sdk_n))<5e-5
    pos=[tuple(world.Transform(Gf.Vec3d(v))) for v in sdk_p];nrm=[norm(direction(v,wn)) for v in sdk_n]
    return [pos[i] for i in corners], [nrm[c if fv else i] for c,i in enumerate(corners)]

def check(st,parts,txt,t,override=None):
    rows=[line.split() for line in txt.splitlines() if line.startswith("Corner ")]
    errors=[0.,0.];corners=0
    for i,part in enumerate(parts):
        want=sdk_reference(st,part,t,override=override if part.endswith("/DQS") else None,independent=True)
        got=[tuple(map(float,x[2:])) for x in rows if int(x[1])==i];assert len(got)==len(want[0])
        for k,r in enumerate(want):
            e=max(math.dist(a[3*k:3*k+3],b) for a,b in zip(got,r));assert e<5e-5,(part,t,k,e)
            errors[k]=max(errors[k],e)
        corners+=len(got)
    return errors,corners

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cook",type=Path,required=True);parser.add_argument("--player",type=Path,required=True);parser.add_argument("--cache",type=Path,required=True)
    parser.add_argument("--strict",action="store_true");parser.add_argument("--output",type=Path)
    a=parser.parse_args();cook=a.cook.resolve(strict=True);player=a.player.resolve(strict=True);cache=a.cache.resolve(strict=True)
    results={}
    with tempfile.TemporaryDirectory(prefix="usd-dqs-") as work:
        base=Path(work)
        def bridge(src,out,mode,expect=0,bake=False):
            cmd=[sys.executable,BRIDGE,src,"--output",out,mode,"--all-samples"]
            if bake:cmd.extend(["--bake-step","1.5"])
            if a.strict:cmd.append("--strict-isolation")
            return run(cmd,expect=expect)
        for label,affine in (("RigidDQS",False),("AffineDQS",True)):
            src=base/(label+".usda");fixture(src,affine);digest=sha(src);st=Usd.Stage.Open(str(src))
            baked=base/(label+"-baked");bridge(src,baked,"--bake-skeleton",bake=True)
            meta=json.loads((baked/"manifest.json").read_text());assert meta["deformation"]=="usdskel-dqs-baked"
            bmax=[0.,0.];delta=0.;corners=0
            for f in meta["frames"]:
                t=f["time_code"]
                for part in f["parts"]:
                    want=sdk_reference(st,part,t,independent=not affine);got=glb_arrays(baked/f["file"],part)
                    for k in range(2):
                        e=max(math.dist(x,y) for x,y in zip(got[k],want[k]));assert e<5e-5
                        bmax[k]=max(bmax[k],e)
                    corners+=len(got[0])
                    if part.endswith("/DQS"):
                        lbs=sdk_reference(st,part,t,force_lbs=True)
                        delta=max(delta,max(math.dist(x,y) for x,y in zip(want[0],lbs[0])))
            assert delta>.02,"DQS did not differ from LBS"
            bg=base/(label+".bgcache")
            report=json.loads(run([sys.executable,ROOT/"tools/cook_geometry_cache.py",baked/"manifest.json","--cache-exe",cache,"--output",bg]).strip().splitlines()[-1])
            assert report["deformation"]=="usdskel-dqs-baked"
            native=base/(label+"-native");parity=cache_glb_parity(bg,meta,baked,glb_arrays);assert parity["max"]==[0.,0.]
            with tempfile.TemporaryDirectory(prefix="usd-dqs-clean-cache-") as clean:
                c=Path(clean)/bg.name;shutil.copy2(bg,c);assert "PASS" in run([cache,"play",c])
            result={"cache_glb_parity":parity,"frames":len(meta["frames"]),"baked_corners":corners,"baked_error":bmax,"dqs_vs_lbs_max_m":delta,"cache_sha256":sha(bg)}
            if affine:
                bridge(src,native,"--native-skeleton",expect=2);assert not native.exists()
                result["native_affine_refused"]=True
            else:
                bridge(src,native,"--native-skeleton");nm=json.loads((native/"manifest.json").read_text());assert nm["normal_policy"]=="rigid-dqs-or-weighted-joint-inverse-transposes"
                glb=native/nm["frames"][0]["file"];bchar=base/(label+".bchar")
                run([cook,"cook",glb,bchar,"--hz","120"]);assert struct.unpack_from("<I",bchar.read_bytes(),8)[0]==6
                times=sorted(set(nm["shape_event_time_codes"]+[i*.5 for i in range(49)]));nmax=[0.,0.];nc=0
                for t in times:
                    e,n=check(st,nm["frames"][0]["parts"],run([cook,"inspect-pose",bchar,str(t/24)]),t)
                    nmax=[max(x,y) for x,y in zip(nmax,e)];nc+=n
                data=glb.read_bytes();doc=json.loads(data[20:20+struct.unpack_from("<I",data,12)[0]])
                node=next(i for i,v in enumerate(doc["nodes"]) if v.get("name")=="/Rig/DQS" and "mesh" in v)
                for w in (-.2,0.,.4,.75,1.,1.3):
                    e,n=check(st,nm["frames"][0]["parts"],run([cook,"inspect-morph",bchar,"0.5",str(node),"0",str(w)]),12,override=w)
                    nmax=[max(x,y) for x,y in zip(nmax,e)];nc+=n
                if a.output: a.output.mkdir(parents=True,exist_ok=True);shutil.copy2(bchar,a.output/bchar.name)
                result.update({"glb_sha256":sha(glb),"cooked_sha256":sha(bchar),"native_poses":len(times),"edits":6,"native_corners":nc,"native_error":nmax})
                assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in run([player,bchar,"--frames","31"])
            bad_cases={}
            for typ in ("badMethod","badIndex","singularBind"):
                bad=base/(label+"-"+typ+".usda");shutil.copy2(src,bad);tmp=Usd.Stage.Open(str(bad))
                api=UsdSkel.BindingAPI(tmp.GetPrimAtPath("/Rig/DQS"))
                if typ=="badMethod":api.GetSkinningMethodAttr().Set("unsupported")
                elif typ=="badIndex":
                    pv=api.GetJointIndicesPrimvar();v=list(pv.Get());v[0]=10000;pv.Set(Vt.IntArray(v))
                else:api.GetGeomBindTransformAttr().Set(Gf.Matrix4d(0.))
                tmp.GetRootLayer().Save();tmp=None;h=sha(bad)
                for mode in ("--native-skeleton","--bake-skeleton"):
                    dest=base/(bad.stem+mode);msg=bridge(bad,dest,mode,expect=2)
                    assert not dest.exists() and sha(bad)==h
                    bad_cases[typ+mode]=msg.strip().splitlines()[-1]
            result["negative_cases"]=bad_cases
            if a.output:
                a.output.mkdir(parents=True,exist_ok=True);shutil.copy2(src,a.output/src.name);shutil.copy2(bg,a.output/bg.name)
            st=None;assert sha(src)==digest;results[label]=result
            print("PASS",label,json.dumps(result),flush=True)
        project=base/"project";project.mkdir();source=project/"asset.usda";store=base/"registry"
        fixture(source,False);trust="--strict-isolation" if a.strict else "--trusted-local-project"
        reimport_trust=[] if a.strict else [trust]
        def editor(*x,expect=0):
            out=run([sys.executable,ROOT/"tools/scene_asset_editor.py","--store",store,*x],expect=expect)
            return json.loads(out) if expect==0 else out
        exe=["--cook",cook,"--player",player,"--cache",cache]
        first=editor("import","rig","--project-root",project,"--source",source.name,*exe,trust,"--native-skeleton","--all-samples")
        assert editor("history","rig")["revisions"][0]["receipt"]["normal_policy"]=="rigid-dqs-or-weighted-joint-inverse-transposes"
        fixture(source,True)
        editor("reimport","rig","--project-root",project,*exe,*reimport_trust,expect=2)
        assert editor("resolve","rig")["revision"]==first["revision"]
        second=editor("import","bake","--project-root",project,"--source",source.name,*exe,trust,"--bake-skeleton","--all-samples","--bake-step","1.5")
        assert editor("history","bake")["revisions"][0]["receipt"]["deformation"]=="usdskel-dqs-baked"
        source.unlink()
        assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in run([player,first["path"],"--frames","31"])
        assert "PASS" in run([cache,"play",second["path"]])
        registry={"native_affine_reimport_refused":True,"active_rig_unchanged":True,"explicit_baked_receipt":True,"source_free_native_and_cache":True}
        print("PASS registry",registry,flush=True)
    if a.output:
        (a.output/"results.json").write_text(json.dumps(results,indent=2))
        (a.output/"registry.json").write_text(json.dumps(registry,indent=2))
if __name__=="__main__":main()
