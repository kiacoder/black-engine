"""Inherited relationship and independent face-corner LBS qualification."""
import argparse,json,math,shutil,struct,sys,tempfile
from pathlib import Path
from pxr import Gf,Usd,UsdGeom,UsdShade,UsdSkel,Vt,Sdf
from usd_moving_skeleton_tests import setup
from usd_skeletal_bake_tests import ROOT,BRIDGE,run,reference,sha,compare_baked_native
from usd_mixed_native_tests import oracle

def normals(mesh,indexed):
    p=mesh.GetPrim();api=UsdGeom.PrimvarsAPI(p);pv=api.GetPrimvar("normals")
    previous=pv.ComputeFlattened() if pv and pv.GetAttr().HasAuthoredValueOpinion() else mesh.GetNormalsAttr().Get()
    interpolation=str(pv.GetInterpolation() if pv and pv.GetAttr().HasAuthoredValueOpinion() else mesh.GetNormalsInterpolation())
    ids=list(mesh.GetFaceVertexIndicesAttr().Get());values=[]
    for c,i in enumerate(ids):
        b=Gf.Vec3f(previous[c if interpolation=="faceVarying" else i] if previous else Gf.Vec3f(0,1,0))
        v=b+Gf.Vec3f(.15*((c//3)%3-1),.11*((c//3)%5-2),.12*((c//3)%7-3))
        if v.GetLength()<.1:v=Gf.Vec3f(0,0,1)
        values.append(v.GetNormalized())
    mesh.GetNormalsAttr().Clear()
    if pv:
        p.RemoveProperty("primvars:normals");p.RemoveProperty("primvars:normals:indices")
    if indexed:
        # Reverse table to ensure index expansion is not equivalent to raw order.
        pv=api.CreatePrimvar("normals",Sdf.ValueTypeNames.Normal3fArray,UsdGeom.Tokens.faceVarying)
        pv.Set(Vt.Vec3fArray(list(reversed(values))))
        pv.SetIndices(Vt.IntArray(list(reversed(range(len(values))))))
        assert list(pv.ComputeFlattened())==values
    else:
        mesh.SetNormalsInterpolation(UsdGeom.Tokens.faceVarying)
        mesh.GetNormalsAttr().Set(Vt.Vec3fArray(values))
    seen={};seams=0
    for i,v in zip(ids,values):
        if i in seen and (seen[i]-v).GetLength()>.01:seams+=1
        seen.setdefault(i,v)
    assert seams>0
    return seams

def make(path,indexed,inherit=True):
    morph=setup(path,False,False);s=Usd.Stage.Open(str(path));mesh=UsdGeom.Mesh(s.GetPrimAtPath(morph))
    root=mesh.GetPrim().GetParent();skel=next(p for p in s.Traverse() if p.IsA(UsdSkel.Skeleton))
    marker=UsdGeom.Mesh(s.GetPrimAtPath(root.GetPath().AppendChild("RigidMarker")))
    seams=normals(mesh,indexed)+normals(marker,not indexed)
    if indexed:marker.GetOrientationAttr().Set(UsdGeom.Tokens.leftHanded)
    if inherit:
        a=UsdSkel.BindingAPI(skel);anim=a.GetAnimationSourceRel().GetTargets()
        root_api=UsdSkel.BindingAPI.Apply(root)
        # Skeleton and animation relationships are authored at different levels.
        root_api.CreateSkeletonRel().SetTargets([skel.GetPath()])
        owner=UsdSkel.BindingAPI.Apply(root.GetParent())
        owner.CreateAnimationSourceRel().SetTargets(anim)
        skel.RemoveProperty("skel:animationSource")
        mesh.GetPrim().RemoveProperty("skel:skeleton")
        # Marker retains explicit local override. SDK must agree with effective owner.
        assert UsdSkel.BindingAPI(mesh.GetPrim()).GetInheritedSkeleton().GetPrim()==skel
        assert UsdSkel.BindingAPI(skel).GetInheritedAnimationSource().GetPath()==anim[0]
    s.GetRootLayer().Save();s=None
    return morph,seams

def expected(stage,part,t,morph,override=None):
    prim=stage.GetPrimAtPath(part)
    if prim.IsA(UsdGeom.Subset):
        mesh=UsdGeom.Mesh(prim.GetParent());faces=list(UsdGeom.Subset(prim).GetIndicesAttr().Get())
    else:
        mesh=UsdGeom.Mesh(prim);excluded=set()
        for subset in UsdShade.MaterialBindingAPI(prim).GetMaterialBindSubsets():
            excluded.update(subset.GetIndicesAttr().Get())
        faces=[i for i in range(len(mesh.GetFaceVertexCountsAttr().Get())) if i not in excluded]
    path=str(mesh.GetPath())
    if UsdSkel.BindingAPI(mesh.GetPrim()).GetJointIndicesPrimvar():
        p,n=reference(stage,t,path,override=override if path==morph else None)
    else:p,n=oracle(stage,path,t)
    return [[arr[i*3+j] for i in faces for j in range(3)] for arr in (p,n)]

def check(st,parts,txt,t,morph,override=None):
    rows=[line.split() for line in txt.splitlines() if line.startswith("Corner ")]
    errors=[0.,0.]
    for i,name in enumerate(parts):
        want=expected(st,name,t,morph,override)
        got=[tuple(map(float,x[2:])) for x in rows if int(x[1])==i]
        assert len(got)==len(want[0]),(name,t)
        for k,r in enumerate(want):
            e=max(math.dist(a[3*k:3*k+3],b) for a,b in zip(got,r))
            assert e<5e-5,(name,t,k,e)
            errors[k]=max(errors[k],e)
    return errors,len(rows)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cook",type=Path,required=True);parser.add_argument("--player",type=Path,required=True)
    parser.add_argument("--cache",type=Path);parser.add_argument("--strict",action="store_true");parser.add_argument("--output",type=Path)
    a=parser.parse_args();cook=a.cook.resolve(strict=True);player=a.player.resolve(strict=True)
    results={}
    with tempfile.TemporaryDirectory(prefix="usd-inherited-normals-") as work:
        base=Path(work)
        def bridge(src,out,mode="--native-skeleton",expect=0):
            cmd=[sys.executable,BRIDGE,src,"--output",out,mode,"--all-samples"]
            if a.strict:cmd.append("--strict-isolation")
            return run(cmd,expect=expect)
        for label,indexed in (("InheritedIndexed",True),("InheritedAuthored",False)):
            src=base/(label+".usda");morph,seams=make(src,indexed);digest=sha(src);out=base/(label+"-bridge")
            bridge(src,out);meta=json.loads((out/"manifest.json").read_text())
            glb=out/meta["frames"][0]["file"];data=glb.read_bytes();doc=json.loads(data[20:20+struct.unpack_from("<I",data,12)[0]])
            assert len(doc["skins"])==1
            cooked=base/(label+".bchar");run([cook,"cook",glb,cooked,"--hz","120"])
            control=base/(label+"-direct.usda");make(control,indexed,False)
            co=base/(label+"-direct");bridge(control,co);cm=json.loads((co/"manifest.json").read_text())
            assert sha(glb)==sha(co/cm["frames"][0]["file"]),"relationship inheritance changed emitted geometry/rig"
            st=Usd.Stage.Open(str(src));tcps=meta["time_codes_per_second"];first=meta["animation_time_codes"][0]
            ts=sorted(set(meta["shape_event_time_codes"]+[i*1.25 for i in range(25)]))
            errors=[0.,0.];corners=0
            for t in ts:
                e,n=check(st,meta["frames"][0]["parts"],run([cook,"inspect-pose",cooked,str((t-first)/tcps)]),t,morph)
                errors=[max(x,y) for x,y in zip(errors,e)];corners+=n
            edit=[0.,0.];target=next(i for i,v in enumerate(doc["nodes"]) if v.get("name")==morph and "mesh" in v)
            for w in (-.2,0.,.4,.75,1.,1.3):
                t=12.5;txt=run([cook,"inspect-morph",cooked,str((t-first)/tcps),str(target),"1",str(w)])
                e,n=check(st,meta["frames"][0]["parts"],txt,t,morph,("stretch",w))
                edit=[max(x,y) for x,y in zip(edit,e)];corners+=n
            baked=compare_baked_native(src,base/(label+"-baked"),cooked,cook,a.cache,
                  lambda stage,part,t:expected(stage,part,t,morph),a.strict,a.output,meta["shape_event_time_codes"],verify_cache_parts=True)
            st=None
            bad_cases={}
            for typ in ("emptyOverride","wrongTarget","ambiguousTarget","orphanRelationship","normalCardinality","normalIndex"):
                bad=base/(label+"-"+typ+".usda");shutil.copy2(src,bad);st=Usd.Stage.Open(str(bad))
                mesh=UsdGeom.Mesh(st.GetPrimAtPath(morph));api=UsdSkel.BindingAPI(mesh.GetPrim());skel=api.GetInheritedSkeleton()
                if typ=="emptyOverride":api.CreateSkeletonRel().SetTargets([])
                elif typ=="wrongTarget":api.CreateSkeletonRel().SetTargets([mesh.GetPath()])
                elif typ=="ambiguousTarget":api.CreateSkeletonRel().SetTargets([skel.GetPath(),mesh.GetPath()])
                elif typ=="orphanRelationship":
                    witness=st.GetPrimAtPath("/RiggedFigure/WorldWitness")
                    UsdSkel.BindingAPI.Apply(witness).CreateSkeletonRel().SetTargets([skel.GetPath()])
                elif typ=="normalCardinality":
                    pv=UsdGeom.PrimvarsAPI(mesh).GetPrimvar("normals")
                    if pv and pv.GetAttr().HasAuthoredValueOpinion():pv.SetIndices(Vt.IntArray([0]))
                    else:mesh.GetNormalsAttr().Set(Vt.Vec3fArray([Gf.Vec3f(0,1,0)]))
                else:
                    pv=UsdGeom.PrimvarsAPI(mesh).GetPrimvar("normals")
                    if not indexed:
                        mesh.GetNormalsAttr().Clear();pv=UsdGeom.PrimvarsAPI(mesh).CreatePrimvar("normals",Sdf.ValueTypeNames.Normal3fArray,UsdGeom.Tokens.faceVarying);pv.Set(Vt.Vec3fArray([Gf.Vec3f(0,1,0)]))
                    pv.SetIndices(Vt.IntArray([999999]*len(mesh.GetFaceVertexIndicesAttr().Get())))
                st.GetRootLayer().Save();st=None;h=sha(bad)
                for mode in ("--native-skeleton","--bake-skeleton"):
                    dest=base/(bad.stem+mode)
                    text=bridge(bad,dest,mode,2)
                    assert not dest.exists() and sha(bad)==h
                    bad_cases[typ+mode]=text.strip()[-300:]
            assert sha(src)==digest
            if a.output:
                a.output.mkdir(parents=True,exist_ok=True)
                shutil.copy2(cooked,a.output/cooked.name);shutil.copy2(src,a.output/src.name)
            # Actual player must reopen source-free native asset.
            src.unlink();shutil.rmtree(out)
            play=run([player,cooked,"--frames","31"])
            assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in play
            result={"seam_corners":seams,"native_pose_times":len(ts),"edit_count":6,"compared_native_corners":corners,
                    "max_pose_position_m":errors[0],"max_pose_normal":errors[1],"edit_error":edit,"direct_binding_glb_equal":True,
                    "baked":baked,"glb_sha256":sha(co/cm["frames"][0]["file"]),"cooked_sha256":sha(cooked),"negative_cases":bad_cases,
                    "player_tail":play[-300:]}
            results[label]=result
            print("PASS",label,json.dumps(result),flush=True)
    if a.output:(a.output/"results.json").write_text(json.dumps(results,indent=2))
if __name__=="__main__":main()
