"""Moving skeleton anchors: independent source joint/world and LBS witnesses."""
import argparse,json,math,shutil,struct,sys,tempfile
from pathlib import Path
from pxr import Gf,Usd,UsdGeom,UsdShade,UsdSkel,Vt,Sdf
from usd_skeletal_bake_tests import ROOT,FIX,BRIDGE,run,reference,sha,compare_baked_native
from usd_mixed_native_tests import cube,oracle
from usd_partitioned_morph_tests import rig_morph,partition
from usd_native_transform_stack_tests import animated,pivot_stack,matrices

def remap_rig(stage,mesh,skel):
    """Eight-weight mapped mesh and reordered sparse animation, independent of world motion."""
    api=UsdSkel.BindingAPI(mesh.GetPrim())
    joints=list(skel.GetJointsAttr().Get())+["UnusedQualificationJoint"]
    skel.GetJointsAttr().Set(Vt.TokenArray(joints))
    for attr in (skel.GetBindTransformsAttr(),skel.GetRestTransformsAttr()):
        attr.Set(Vt.Matrix4dArray(list(attr.Get())+[Gf.Matrix4d(1.)]))
    ids=api.GetJointIndicesPrimvar();weights=api.GetJointWeightsPrimvar()
    old_ids=list(ids.Get());old_weights=list(weights.Get())
    assert ids.GetElementSize()==weights.GetElementSize()==4
    new_ids=[];new_weights=[]
    for i in range(0,len(old_ids),4):
        new_ids.extend(range(8) if i==0 else old_ids[i:i+4]+[0]*4)
        new_weights.extend([.125]*8 if i==0 else old_weights[i:i+4]+[0.]*4)
    local=sorted({j for j,w in zip(new_ids,new_weights) if w>0},reverse=True)
    assert 8<len(local)<len(joints)
    api.CreateJointsAttr(Vt.TokenArray([joints[j] for j in local]))
    ids.SetElementSize(8);weights.SetElementSize(8)
    ids.Set(Vt.IntArray([local.index(j) if w>0 else 0 for j,w in zip(new_ids,new_weights)]))
    weights.Set(Vt.FloatArray(new_weights))
    anim=UsdSkel.Animation(stage.GetPrimAtPath(UsdSkel.BindingAPI(skel.GetPrim()).GetAnimationSourceRel().GetTargets()[0]))
    aj=list(anim.GetJointsAttr().Get());order=[len(aj)-1,7,3,0]
    for attr in (anim.GetTranslationsAttr(),anim.GetRotationsAttr(),anim.GetScalesAttr()):
        for t in attr.GetTimeSamples():
            vals=attr.Get(t);attr.Set(type(vals)([vals[i] for i in order]),t)
    anim.GetJointsAttr().Set(Vt.TokenArray([aj[i] for i in order]))
    return joints

def setup(path,dual=False,shared=False):
    stage=Usd.Stage.Open(str(FIX/"RiggedFigure.usdz"))
    assert stage.GetRootLayer().Export(str(path));stage=None
    stage=Usd.Stage.Open(str(path));mesh=rig_morph(stage)
    skel=next(UsdSkel.Skeleton(p) for p in stage.Traverse() if p.IsA(UsdSkel.Skeleton))
    joints=remap_rig(stage,mesh,skel)
    # A nonidentity affine bind containing shear, scale and translation.
    bind=UsdSkel.BindingAPI(mesh.GetPrim())
    bind.GetGeomBindTransformAttr().Set(Gf.Matrix4d(1.05,.08,0,0, 0,.91,.11,0, .04,0,1.08,0, .12,-.08,.04,1))
    # Mesh ordinary xform intentionally differs. USD evaluates skinned points
    # in skeleton space, then applies the skeleton's world matrix once.
    mesh.AddTranslateOp(opSuffix="ordinaryMesh").Set(Gf.Vec3d(4.,-3.,2.))
    partition(stage,mesh)
    marker=cube(stage,str(skel.GetPrim().GetParent().GetPath())+"/RigidMarker")
    marker.AddTranslateOp().Set(Gf.Vec3d(-5,7,3))
    marker_api=UsdSkel.BindingAPI.Apply(marker.GetPrim())
    marker_api.CreateSkeletonRel().SetTargets([skel.GetPath()])
    marker_api.CreateGeomBindTransformAttr().Set(Gf.Matrix4d(.3,0,0,0, 0,.4,0,0, 0,0,.35,0, 1.2,.3,.2,1))
    marker_api.CreateJointsAttr([joints[7]])
    marker_api.CreateJointIndicesPrimvar(True,1).Set(Vt.IntArray([0]))
    marker_api.CreateJointWeightsPrimvar(True,1).Set(Vt.FloatArray([1.]))
    # Full ancestor pivot stack plus local Skeleton xform.
    pivot_stack(UsdGeom.Xformable(stage.GetPrimAtPath("/RiggedFigure")))
    root=UsdGeom.Xformable(skel.GetPrim().GetParent())
    animated(root.AddTranslateOp(opSuffix="rootTravel"),Gf.Vec3d(0,0,0),Gf.Vec3d(.35,.15,-.2))
    animated(skel.AddRotateYOp(opSuffix="skeletonTurn"),-15.,135.)
    animated(skel.AddScaleOp(opSuffix="skeletonShape"),Gf.Vec3f(1,.85,1.1),Gf.Vec3f(.9,1.15,.8))
    # An unskinned sibling actually follows the common ancestor.
    witness=cube(stage,"/RiggedFigure/WorldWitness")
    witness.AddTranslateOp().Set(Gf.Vec3d(-1.5,0,.1));witness.AddScaleOp().Set(Gf.Vec3f(.3,.3,.3))
    if dual:
        other=Usd.Stage.Open(str(FIX/"RiggedSimple.usdz"))
        assert Sdf.CopySpec(other.GetRootLayer(),Sdf.Path("/RiggedSimple"),stage.GetRootLayer(),Sdf.Path("/RiggedSimple"))
        other=None
        top=UsdGeom.Xformable(stage.GetPrimAtPath("/RiggedSimple"))
        animated(top.AddTranslateOp(opSuffix="outsideReset"),Gf.Vec3d(-2.,0,0),Gf.Vec3d(3.,.4,0))
        prop=cube(stage,"/RiggedSimple/OutsideWitness")
        prop.AddScaleOp().Set(Gf.Vec3f(.3,.3,.3))
        simple=next(UsdSkel.Skeleton(p) for p in stage.Traverse() if p.IsA(UsdSkel.Skeleton) and str(p.GetPath()).startswith("/RiggedSimple/"))
        detached=UsdGeom.Xformable(simple.GetPrim().GetParent())
        detached.SetResetXformStack(not shared)
        detached.AddTranslateOp(opSuffix="detachedOrigin").Set(Gf.Vec3d(2.5,0,.3))
        animated(detached.AddRotateZOp(opSuffix="detachedSpin"),0.,270.)
        animated(simple.AddRotateXOp(opSuffix="localSpin"),-20.,80.)
    morph_path=str(mesh.GetPath())
    if shared:
        parent=UsdGeom.Xform.Define(stage,"/CommonCarrier")
        animated(parent.AddTranslateOp(),Gf.Vec3d(0,0,0),Gf.Vec3d(.2,.7,-.3))
        animated(parent.AddOrientOp(),Gf.Quatf(1.),Gf.Quatf(math.cos(.35),Gf.Vec3f(0,math.sin(.35),0)))
        parent.AddScaleOp().Set(Gf.Vec3f(1.05,.95,1.15))
        editor=Usd.NamespaceEditor(stage)
        for name in ("RiggedFigure","RiggedSimple"):
            assert editor.MovePrimAtPath("/"+name,"/CommonCarrier/"+name)
            assert editor.CanApplyEdits()
            assert editor.ApplyEdits()
        morph_path="/CommonCarrier"+morph_path
    stage.SetStartTimeCode(0);stage.SetEndTimeCode(50 if dual else 30);stage.SetTimeCodesPerSecond(24)
    UsdGeom.SetStageUpAxis(stage,UsdGeom.Tokens.z if dual else UsdGeom.Tokens.y)
    UsdGeom.SetStageMetersPerUnit(stage,.01 if dual else 1.)
    stage.GetRootLayer().Save()
    return morph_path

def source_basis(stage):
    meters=UsdGeom.GetStageMetersPerUnit(stage)
    if UsdGeom.GetStageUpAxis(stage)==UsdGeom.Tokens.z:return Gf.Matrix4d(meters,0,0,0, 0,0,-meters,0, 0,meters,0,0, 0,0,0,1)
    return Gf.Matrix4d(meters,0,0,0, 0,meters,0,0, 0,0,meters,0, 0,0,0,1)

def expected(stage,part,t,morph_path,override=None):
    prim=stage.GetPrimAtPath(part)
    if prim.IsA(UsdGeom.Subset):
        mesh=UsdGeom.Mesh(prim.GetParent());faces=list(UsdGeom.Subset(prim).GetIndicesAttr().Get())
    else:
        mesh=UsdGeom.Mesh(prim)
        excluded=set()
        for subset in UsdShade.MaterialBindingAPI(prim).GetMaterialBindSubsets():
            excluded.update(subset.GetIndicesAttr().Get())
        faces=[i for i in range(len(mesh.GetFaceVertexCountsAttr().Get())) if i not in excluded]
    path=str(mesh.GetPath())
    if UsdSkel.BindingAPI(mesh.GetPrim()).GetSkeletonRel().IsAuthored():
        p,n=reference(stage,t,path,override=override if path==morph_path else None)
    else:p,n=oracle(stage,path,t)
    return [[arr[i*3+j] for i in faces for j in range(3)] for arr in (p,n)]

def check_corners(stage,parts,text,t,morph_path,override=None):
    rows=[line.split() for line in text.splitlines() if line.startswith("Corner ")]
    maximum=[0.,0.]
    for i,name in enumerate(parts):
        want=expected(stage,name,t,morph_path,override)
        got=[tuple(map(float,x[2:])) for x in rows if int(x[1])==i]
        assert len(got)==len(want[0]),(name,t,len(got),len(want[0]))
        for k,r in enumerate(want):
            e=max(math.dist(a[3*k:3*k+3],b) for a,b in zip(got,r))
            assert e<5e-5,(name,t,k,e)
            maximum[k]=max(maximum[k],e)
    return maximum

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cook",type=Path,required=True);parser.add_argument("--player",type=Path,required=True)
    parser.add_argument("--cache",type=Path);parser.add_argument("--strict",action="store_true");parser.add_argument("--output",type=Path)
    parser.add_argument("--case",choices=("MovingRig","DualRigResetZcm","SharedCarrierZcm"))
    a=parser.parse_args();cook=a.cook.resolve(strict=True);player=a.player.resolve(strict=True)
    results={}
    with tempfile.TemporaryDirectory(prefix="usd-moving-skeleton-") as work:
        base=Path(work)
        for label,dual,shared in (("MovingRig",False,False),("DualRigResetZcm",True,False),("SharedCarrierZcm",True,True)):
            if a.case and a.case!=label:continue
            src=base/(label+".usda");morph_path=setup(src,dual,shared);digest=sha(src);out=base/(label+"-bridge")
            cmd=[sys.executable,BRIDGE,src,"--output",out,"--native-skeleton","--all-samples"]
            if a.strict:cmd.append("--strict-isolation")
            run(cmd);meta=json.loads((out/"manifest.json").read_text())
            glb=out/meta["frames"][0]["file"];data=glb.read_bytes();n=struct.unpack_from("<I",data,12)[0];doc=json.loads(data[20:20+n])
            assert len(doc["skins"])==(2 if dual else 1)
            assert all(doc["nodes"][s["skeleton"]]["name"].endswith("#skin-root") for s in doc["skins"])
            cooked=base/(label+".bchar");run([cook,"cook",glb,cooked,"--hz","120"])
            assert struct.unpack_from("<I",cooked.read_bytes(),8)[0]==5
            stage=Usd.Stage.Open(str(src));tcps=meta["time_codes_per_second"];first=meta["animation_time_codes"][0]
            basis=source_basis(stage);cache=UsdSkel.Cache()
            for p in stage.Traverse():
                if p.IsA(UsdSkel.Root):assert cache.Populate(UsdSkel.Root(p),Usd.PrimDefaultPredicate)
            skins=[]
            for skin in doc["skins"]:
                path=skin["name"];prim=stage.GetPrimAtPath(path)
                assert prim and prim.IsA(UsdSkel.Skeleton)
                query=cache.GetSkelQuery(UsdSkel.Skeleton(prim))
                root=skin["skeleton"];anchor=next(i for i,v in enumerate(doc["nodes"]) if v.get("name")==path)
                assert root in doc["nodes"][anchor]["children"]
                assert [doc["nodes"][i]["name"] for i in skin["joints"]]==list(query.GetJointOrder())
                skins.append((skin,prim,query,root,anchor))
            if shared:
                carriers=[i for i,v in enumerate(doc["nodes"]) if v.get("name")=="/CommonCarrier"]
                assert len(carriers)==1
                parent_of={c:i for i,v in enumerate(doc["nodes"]) for c in v.get("children",[])}
                for _,_,_,_,anchor in skins:
                    lineage=set();i=anchor
                    while i in parent_of:i=parent_of[i];lineage.add(i)
                    assert carriers[0] in lineage
            # The skin mesh nodes are scene roots at identity; never re-parent
            # them underneath animated skeletal ancestry and transform twice.
            for i,node in enumerate(doc["nodes"]):
                if "skin" in node:
                    assert i in doc["scenes"][0]["nodes"]
                    assert "matrix" not in node and "translation" not in node
            times=sorted(set(meta["shape_event_time_codes"]+[i*.625 for i in range((80 if dual else 48)+1)]))
            matrix_max=0.;matrix_checks=0;corner_max=[0.,0.]
            for t in times:
                seconds=(t-first)/tcps
                got=matrices(run([cook,"inspect-node-pose",cooked,str(seconds)]))
                tc=Usd.TimeCode(t);xc=UsdGeom.XformCache(tc)
                for skin,prim,query,root,anchor in skins:
                    root_world=xc.GetLocalToWorldTransform(prim)
                    sdk_joints=query.ComputeJointSkelTransforms(tc)
                    values=[(root,root_world),(anchor,root_world)]+[(i,m*root_world) for i,m in zip(skin["joints"],sdk_joints)]
                    for i,m in values:
                        expected_matrix=basis.GetInverse()*m*basis
                        err=max(abs(got[i][r*4+c]-expected_matrix[r][c]) for r in range(4) for c in range(4))
                        assert err<5e-5,(label,prim.GetPath(),t,i,err)
                        matrix_max=max(matrix_max,err);matrix_checks+=1
                e=check_corners(stage,meta["frames"][0]["parts"],run([cook,"inspect-pose",cooked,str(seconds)]),t,morph_path)
                corner_max=[max(x,y) for x,y in zip(corner_max,e)]
            target=next(i for i,v in enumerate(doc["nodes"]) if v.get("name")==morph_path and "mesh" in v)
            edit_max=[0.,0.]
            for w in (-.3,0.,.2,.4,.75,1.,1.3):
                t=12.5;out_text=run([cook,"inspect-morph",cooked,str((t-first)/tcps),str(target),"1",str(w)])
                assert "Linked parts 3" in out_text
                e=check_corners(stage,meta["frames"][0]["parts"],out_text,t,morph_path,("stretch",w))
                edit_max=[max(x,y) for x,y in zip(edit_max,e)]
            baked=compare_baked_native(src,base/(label+"-baked"),cooked,cook,a.cache,
                  lambda st,part,t:expected(st,part,t,morph_path),a.strict,a.output,meta["shape_event_time_codes"],verify_cache_parts=True)
            stage=None;assert sha(src)==digest
            for typ in ("meshOnly","singularBind","animatedBind","animatedMatrix"):
                bad=base/(label+"-"+typ+".usda");shutil.copy2(src,bad);st=Usd.Stage.Open(str(bad))
                mesh=UsdGeom.Mesh(st.GetPrimAtPath(morph_path));api=UsdSkel.BindingAPI(mesh.GetPrim())
                if typ=="meshOnly":animated(mesh.AddTranslateOp(opSuffix="bad"),Gf.Vec3d(0),Gf.Vec3d(1))
                elif typ=="singularBind":api.GetGeomBindTransformAttr().Set(Gf.Matrix4d(0.))
                elif typ=="animatedBind":animated(api.GetGeomBindTransformAttr(),Gf.Matrix4d(1.),Gf.Matrix4d().SetTranslate(Gf.Vec3d(1,0,0)))
                else:
                    skel=UsdGeom.Xformable(st.GetPrimAtPath(api.GetSkeletonRel().GetTargets()[0]))
                    animated(skel.AddTransformOp(opSuffix="bad"),Gf.Matrix4d(1.),Gf.Matrix4d().SetTranslate(Gf.Vec3d(1,0,0)))
                st.GetRootLayer().Save();st=None;bad_digest=sha(bad);dest=base/(bad.stem+"-out")
                cmd=[sys.executable,BRIDGE,bad,"--output",dest,"--native-skeleton","--all-samples"]
                if a.strict:cmd.append("--strict-isolation")
                text=run(cmd,expect=2)
                expected_text={"meshOnly":"mesh-only ancestry","singularBind":"skeletal matrix","animatedBind":"unsupported animated attribute","animatedMatrix":"animated matrix"}
                assert expected_text[typ] in text,(typ,text)
                assert not dest.exists() and sha(bad)==bad_digest
            project=base/(label+"-project");project.mkdir();shutil.copy2(src,project/src.name)
            registry=base/(label+"-registry");trust="--strict-isolation" if a.strict else "--trusted-local-project"
            def editor(*args):
                return json.loads(run([sys.executable,ROOT/"tools/scene_asset_editor.py","--store",registry,*args]))
            tools=["--cook",cook,"--player",player]
            r1=editor("import",label.lower(),"--project-root",project,"--source",src.name,*tools,trust,"--native-skeleton","--all-samples")
            st=Usd.Stage.Open(str(project/src.name))
            st.GetPrimAtPath("/CommonCarrier/RiggedFigure" if shared else "/RiggedFigure").GetAttribute("xformOp:translate:travel").Set(Gf.Vec3d(.9,.2,.3),30)
            st.GetRootLayer().Save();st=None
            r2=editor("reimport",label.lower(),"--project-root",project,*tools,*(() if a.strict else (trust,)))
            assert r1["asset_id"]==r2["asset_id"] and r1["revision"]!=r2["revision"] and r1["cooked_sha256"]!=r2["cooked_sha256"]
            editor("rollback",label.lower(),r1["revision"]);resolved=editor("resolve",label.lower())
            assert resolved["cooked_sha256"]==r1["cooked_sha256"]
            (project/src.name).unlink();src.unlink();shutil.rmtree(out)
            assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in run([player,cooked,"--frames","31"])
            assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in run([player,resolved["path"],"--frames","31"])
            results[label]={"times":len(times),"matrix_checks":matrix_checks,"matrix_max":matrix_max,"skins":len(skins),"joints":sum(len(s[0]["joints"]) for s in skins),"parts":len(meta["frames"][0]["parts"]),"corner_max":corner_max,"logical_edits":7,"edited_max":edit_max,"baked_parity":baked,"glb_sha256":meta["frames"][0]["sha256"],"cooked_sha256":sha(cooked),"source_sha256":digest}
            if a.output:a.output.mkdir(parents=True,exist_ok=True);shutil.copy2(cooked,a.output/cooked.name)
            print(label,results[label],flush=True)
    if a.output:(a.output/"results.json").write_text(json.dumps(results,indent=2)+"\n",encoding="utf-8")
    print("USD_MOVING_SKELETON PASS",flush=True)
if __name__=="__main__":main()
