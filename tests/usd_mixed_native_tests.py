"""Independent native morph-only and mixed animated USD scene qualification."""
import argparse,json,math,shutil,struct,sys,tempfile
from pathlib import Path
from pxr import Usd,UsdGeom,UsdSkel,Gf,Vt,Sdf
from usd_skeletal_bake_tests import ROOT,FIX,BRIDGE,run,reference,sha,axis,norm,direction,normal_matrix,compare_baked_native

def cube(stage,path):
    mesh=UsdGeom.Mesh.Define(stage,path)
    pts=[(-.4,-.4,-.4),(.4,-.4,-.4),(.4,.4,-.4),(-.4,.4,-.4),
         (-.4,-.4,.4),(.4,-.4,.4),(.4,.4,.4),(-.4,.4,.4)]
    ids=[0,2,1,0,3,2,4,5,6,4,6,7,0,4,7,0,7,3,1,2,6,1,6,5,0,1,5,0,5,4,3,7,6,3,6,2]
    mesh.CreatePointsAttr(Vt.Vec3fArray([Gf.Vec3f(*p) for p in pts]))
    mesh.CreateFaceVertexCountsAttr(Vt.IntArray([3]*12))
    mesh.CreateFaceVertexIndicesAttr(Vt.IntArray(ids))
    mesh.CreateSubdivisionSchemeAttr(UsdGeom.Tokens.none)
    mesh.CreateNormalsAttr(Vt.Vec3fArray([Gf.Vec3f(*norm(p)) for p in pts]))
    mesh.SetNormalsInterpolation(UsdGeom.Tokens.vertex)
    return mesh

def build_morph(stage,animated,root_path="/MorphRoot"):
    root=UsdSkel.Root.Define(stage,root_path)
    parent=UsdGeom.Xform.Define(stage,root_path+"/Carrier")
    translate=parent.AddTranslateOp()
    translate.Set(Gf.Vec3d(2.,.7,-.3))
    if animated:
        translate.Set(Gf.Vec3d(2.,.7,-.3),0)
        translate.Set(Gf.Vec3d(2.4,1.1,.2),30)
        orient=parent.AddOrientOp()
        orient.Set(Gf.Quatf(1.),0);orient.Set(Gf.Quatf(math.cos(.35),Gf.Vec3f(0,math.sin(.35),0)),30)
    parent.AddScaleOp().Set(Gf.Vec3f(1.25,.75,1.125))
    mesh=cube(stage,root_path+"/Carrier/Face")
    if animated:
        op=mesh.AddTranslateOp()
        op.Set(Gf.Vec3d(0,0,0),0);op.Set(Gf.Vec3d(.3,.2,0),12);op.Set(Gf.Vec3d(0,.1,.2),30)
    anim=UsdSkel.Animation.Define(stage,root_path+"/Shapes")
    anim.CreateBlendShapesAttr(["stretch","squash"])
    weights=anim.CreateBlendShapeWeightsAttr()
    weights.Set(Vt.FloatArray([0.,.1]),0);weights.Set(Vt.FloatArray([.9,.7]),15);weights.Set(Vt.FloatArray([.2,0.]),30)
    a=UsdSkel.BlendShape.Define(stage,root_path+"/Stretch")
    a.CreatePointIndicesAttr([2,3,6,7])
    a.CreateOffsetsAttr([(0,.5,0)]*4)
    a.CreateNormalOffsetsAttr([(.08,.02,0)]*4)
    mid=a.CreateInbetween("mid");mid.SetWeight(.4);mid.SetOffsets([(0,.13,.12)]*4)
    mid.SetNormalOffsets([(0,.04,.05)]*4)
    b=UsdSkel.BlendShape.Define(stage,root_path+"/Squash")
    b.CreateOffsetsAttr([(0,0,-.15),(0,0,-.15),(0,0,-.1),(0,0,-.1),(0,0,.15),(0,0,.15),(0,0,.1),(0,0,.1)])
    bind=UsdSkel.BindingAPI.Apply(mesh.GetPrim())
    bind.CreateAnimationSourceRel().SetTargets([anim.GetPath()])
    bind.CreateBlendShapesAttr(["squash","stretch"])
    bind.CreateBlendShapeTargetsRel().SetTargets([b.GetPath(),a.GetPath()])
    return mesh

def build_rigid(stage):
    root=UsdGeom.Xform.Define(stage,"/RigidAssembly")
    tr=root.AddTranslateOp()
    tr.Set(Gf.Vec3d(-2.,.5,0.),0);tr.Set(Gf.Vec3d(-2.2,.95,.2),10);tr.Set(Gf.Vec3d(-1.6,1.1,-.4),30)
    q=root.AddOrientOp()
    q.Set(Gf.Quatf(1.),0);q.Set(Gf.Quatf(math.cos(.6),Gf.Vec3f(0,math.sin(.6),0)),30)
    child=UsdGeom.Xform.Define(stage,"/RigidAssembly/Joint")
    child.AddTranslateOp().Set(Gf.Vec3d(.5,0,.25))
    sc=child.AddScaleOp()
    sc.Set(Gf.Vec3f(.7,.7,.7),0);sc.Set(Gf.Vec3f(1.3,.8,.9),30)
    a=cube(stage,"/RigidAssembly/Joint/Prop")
    a.AddTranslateOp().Set(Gf.Vec3d(0,.4,0))
    sibling=cube(stage,"/RigidAssembly/Sibling")
    sibling.AddTranslateOp().Set(Gf.Vec3d(-.9,0,0))
    sibling.AddScaleOp().Set(Gf.Vec3f(.4,.4,.4))

def oracle(stage,part,t,override=None):
    prim=stage.GetPrimAtPath(part)
    api=UsdSkel.BindingAPI(prim)
    if api.GetSkeletonRel().IsAuthored():return reference(stage,t,part)
    mesh=UsdGeom.Mesh(prim);time=Usd.TimeCode(t)
    points=[Gf.Vec3d(p) for p in mesh.GetPointsAttr().Get(time)]
    normals=[Gf.Vec3d(n) for n in mesh.GetNormalsAttr().Get(time)]
    names=list(api.GetBlendShapesAttr().Get() or [])
    if names:
        anim=UsdSkel.Animation(api.GetInheritedAnimationSource())
        an=list(anim.GetBlendShapesAttr().Get());weights=anim.GetBlendShapeWeightsAttr().Get(time)
        for name,path in zip(names,api.GetBlendShapeTargetsRel().GetTargets()):
            shape=UsdSkel.BlendShape(stage.GetPrimAtPath(path))
            ids=shape.GetPointIndicesAttr().Get() or range(len(points))
            weight=float(override[1] if override and name==override[0] else weights[an.index(name)])
            entries=[(0.,[],[]),(1.,shape.GetOffsetsAttr().Get(),shape.GetNormalOffsetsAttr().Get() or [])]
            entries.extend((float(ib.GetWeight()),ib.GetOffsets(),ib.GetNormalOffsets() or []) for ib in shape.GetAuthoredInbetweens())
            entries.sort(key=lambda e:e[0]);segment=next((k for k in range(len(entries)-1) if weight<=entries[k+1][0]),len(entries)-2)
            lo,hi=entries[segment:segment+2];u=(weight-lo[0])/(hi[0]-lo[0])
            for row,coef in ((lo,1-u),(hi,u)):
                for i,v in zip(ids,row[1]):points[i]+=Gf.Vec3d(v)*coef
                for i,v in zip(ids,row[2]):normals[i]+=Gf.Vec3d(v)*coef
    xform=UsdGeom.XformCache(time).GetLocalToWorldTransform(prim)
    up=str(UsdGeom.GetStageUpAxis(stage));meters=UsdGeom.GetStageMetersPerUnit(stage)
    pos=[tuple(v*meters for v in axis(xform.Transform(p),up)) for p in points]
    nrm=[norm(axis(direction(n,normal_matrix(xform)),up)) for n in normals]
    ids=list(mesh.GetFaceVertexIndicesAttr().Get(time))
    if (str(mesh.GetOrientationAttr().Get())=="leftHanded") != (xform.GetDeterminant()<0):
        for i in range(0,len(ids),3):ids[i+1],ids[i+2]=ids[i+2],ids[i+1]
    return [pos[i] for i in ids],[nrm[i] for i in ids]

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cook",type=Path,required=True);parser.add_argument("--player",type=Path,required=True)
    parser.add_argument("--cache",type=Path);parser.add_argument("--strict",action="store_true");parser.add_argument("--output",type=Path)
    a=parser.parse_args();cook=a.cook.resolve(strict=True);player=a.player.resolve(strict=True)
    results={}
    with tempfile.TemporaryDirectory(prefix="usd-mixed-native-") as work:
        base=Path(work)
        for name in ("MorphOnly","MultiMorph","MixedScene"):
            src=base/(name+".usda")
            if name=="MixedScene":
                st=Usd.Stage.Open(str(FIX/"RiggedFigure.usdz"));assert st.GetRootLayer().Export(str(src));st=None
                st=Usd.Stage.Open(str(src));build_morph(st,True);build_rigid(st)
            else:
                st=Usd.Stage.CreateNew(str(src));build_morph(st,False)
                if name=="MultiMorph":
                    sibling=build_morph(st,True,"/OtherMorphRoot")
                    UsdGeom.Xformable(sibling.GetPrim().GetParent()).GetOrderedXformOps()[0].Set(Gf.Vec3d(-1.,1.,.2),0)
                    anim=UsdSkel.Animation(st.GetPrimAtPath("/OtherMorphRoot/Shapes"))
                    weights=anim.GetBlendShapeWeightsAttr()
                    weights.Set(Vt.FloatArray([-.3,.2]),0);weights.Set(Vt.FloatArray([1.2,.3]),18);weights.Set(Vt.FloatArray([.6,.1]),30)
            st.SetStartTimeCode(0);st.SetEndTimeCode(30);st.SetTimeCodesPerSecond(24)
            UsdGeom.SetStageUpAxis(st,UsdGeom.Tokens.y);UsdGeom.SetStageMetersPerUnit(st,1.)
            st.GetRootLayer().Save();st=None
        st=Usd.Stage.Open(str(base/"MixedScene.usda"));UsdGeom.SetStageUpAxis(st,UsdGeom.Tokens.z);UsdGeom.SetStageMetersPerUnit(st,.01)
        assert st.Export(str(base/"MixedZcm.usda"));st=None
        # The native profile must fail for unsupported skeletal ancestry,
        # noncanonical pivots, orphan animation, and invalid morph-only bindings.
        for label in ("animated_skin","animated_matrix","orphan_rigid","bad_morph_source","morph_joint","bake_bad_morph","inverse_scale"):
            src=base/(label+".usda");shutil.copy2(base/"MixedScene.usda",src);st=Usd.Stage.Open(str(src))
            if label=="animated_skin":
                m=next(p for p in st.Traverse() if p.IsA(UsdGeom.Mesh) and UsdSkel.BindingAPI(p).GetSkeletonRel().IsAuthored())
                root=UsdGeom.Xformable(m);op=root.AddTranslateOp(opSuffix="bad")
                op.Set(Gf.Vec3d(0),0);op.Set(Gf.Vec3d(1,0,0),30)
            elif label=="animated_matrix":
                x=UsdGeom.Xformable(st.GetPrimAtPath("/RigidAssembly"));op=x.AddTransformOp(opSuffix="animated")
                op.Set(Gf.Matrix4d(1.),0);op.Set(Gf.Matrix4d().SetTranslate(Gf.Vec3d(.3,0,0)),30)
            elif label=="orphan_rigid":
                x=UsdGeom.Xform.Define(st,"/NoGeometry");op=x.AddTranslateOp();op.Set(Gf.Vec3d(0),0);op.Set(Gf.Vec3d(1),30)
            elif label in {"bad_morph_source","bake_bad_morph"}:
                UsdSkel.BindingAPI(st.GetPrimAtPath("/MorphRoot/Carrier/Face")).GetAnimationSourceRel().SetTargets(["/Missing"])
            elif label=="morph_joint":
                api=UsdSkel.BindingAPI(st.GetPrimAtPath("/MorphRoot/Carrier/Face"));api.CreateJointIndicesPrimvar(False,1).Set([0]*8)
                api.CreateJointWeightsPrimvar(False,1).Set([1.]*8)
            elif label=="inverse_scale":
                x=UsdGeom.Xformable(st.GetPrimAtPath("/RigidAssembly/Joint"))
                x.AddScaleOp(isInverseOp=True)
            st.GetRootLayer().Save();st=None;digest=sha(src);dest=base/(label+"-out")
            cmd=[sys.executable,BRIDGE,src,"--output",dest,"--all-samples","--bake-skeleton" if label=="bake_bad_morph" else "--native-skeleton"]
            if a.strict:cmd.append("--strict-isolation")
            run(cmd,expect=2);assert not dest.exists() and sha(src)==digest
        print("PASS seven mixed/morph refusal cases",flush=True)
        for name,skin_count,part_count in (("MorphOnly",0,1),("MultiMorph",0,2),("MixedScene",1,4),("MixedZcm",1,4)):
            src=base/(name+".usda");digest=sha(src);out=base/(name+"-bridge")
            cmd=[sys.executable,BRIDGE,src,"--output",out,"--native-skeleton","--all-samples"]
            if a.strict:cmd.append("--strict-isolation")
            run(cmd);meta=json.loads((out/"manifest.json").read_text())
            glb=out/meta["frames"][0]["file"];data=glb.read_bytes();size=struct.unpack_from("<I",data,12)[0];doc=json.loads(data[20:20+size])
            assert len(doc.get("skins",[]))==skin_count and len(doc["meshes"])==part_count
            assert len(meta["frames"][0]["parts"])==part_count
            assert any(c["target"]["path"]=="weights" for c in doc["animations"][0]["channels"])
            if skin_count==0:assert not any("skin" in n for n in doc["nodes"])
            else:
                assert any(c["target"]["path"]=="rotation" and doc["nodes"][c["target"]["node"]]["name"]=="/RigidAssembly" for c in doc["animations"][0]["channels"])
            cooked=base/(name+".bchar");receipt=run([cook,"cook",glb,cooked,"--hz","120"])
            assert f"Skins: {skin_count}" in receipt
            st=Usd.Stage.Open(str(src));events=meta["shape_event_time_codes"];tcps=meta["time_codes_per_second"]
            assert struct.unpack_from("<I",cooked.read_bytes(),8)[0]==5
            morph_part=next(i for i,p in enumerate(meta["frames"][0]["parts"]) if "/MorphRoot/Carrier/Face" in p)
            driver_meta=doc["meshes"][morph_part]["extras"]["blackUsdMorphDrivers"]
            assert [v["name"] for v in driver_meta]==["squash","stretch","stretch"]
            assert [round(v["knot"],4) for v in driver_meta]==[1.,.4,1.]
            driver_node=next(i for i,n in enumerate(doc["nodes"]) if n.get("mesh")==morph_part)
            max_override_error=0.
            for w in (-.3,0.,.2,.4,.75,1.,1.3):
                t=12.5
                text=run([cook,"inspect-morph",cooked,format((t-events[0])/tcps,".17g"),str(driver_node),"1",str(w)])
                assert "Driver stretch" in text and "lanes=2" in text
                actual=[tuple(map(float,line.split()[2:])) for line in text.splitlines() if line.startswith(f"Corner {morph_part} ")]
                expected=oracle(st,meta["frames"][0]["parts"][morph_part],t,("stretch",w))
                assert len(actual)==len(expected[0])
                err=max(max(math.dist(v[k*3:k*3+3],ref) for v,ref in zip(actual,expected[k])) for k in (0,1))
                assert err<5e-5,(name,w,err)
                max_override_error=max(max_override_error,err)
            print(f"PASS {name} logical stretch driver; 7 signed/knot/interval edits, max error {max_override_error:g}",flush=True)
            # Corrupt only metadata; a well-formed GLB with a duplicate driver knot must refuse.
            if name=="MorphOnly":
                bad_doc=json.loads(json.dumps(doc))
                bad_doc["meshes"][morph_part]["extras"]["blackUsdMorphDrivers"][1]["knot"]=1.
                raw=json.dumps(bad_doc,separators=(",",":")).encode()
                raw+=b" "*((-len(raw))%4)
                payload=struct.pack("<II",len(raw),0x4e4f534a)+raw+data[20+size:]
                bad_glb=base/"bad-driver.glb";bad_glb.write_bytes(struct.pack("<III",0x46546c67,2,12+len(payload))+payload)
                bad_cooked=base/"bad-driver.bchar"
                run([cook,"cook",bad_glb,bad_cooked],expect=1);assert not bad_cooked.exists()
            check=sorted(set(events+[sum(pair)/2 for pair in zip(events,events[1:])]+[i*.75 for i in range(41)]))
            maxerr=[0.,0.];per_part={}
            for t in check:
                text=run([cook,"inspect-pose",cooked,format((t-events[0])/tcps,".17g")])
                corners=[line.split() for line in text.splitlines() if line.startswith("Corner ")]
                for i,part in enumerate(meta["frames"][0]["parts"]):
                    expected=oracle(st,part,t);actual=[tuple(map(float,line[2:])) for line in corners if int(line[1])==i]
                    assert len(actual)==len(expected[0]),(name,part,len(actual),len(expected[0]))
                    errs=[max(math.dist(v[k*3:k*3+3],r) for v,r in zip(actual,expected[k])) for k in (0,1)]
                    assert max(errs)<5e-5,(name,part,t,errs)
                    maxerr=[max(x,y) for x,y in zip(maxerr,errs)]
                    per_part[part]=[max(x,y) for x,y in zip(per_part.get(part,[0.,0.]),errs)]
            baked_result=compare_baked_native(src,base/(name+"-baked"),cooked,cook,a.cache,oracle,a.strict,a.output,meta["shape_event_time_codes"])
            st=None;assert sha(src)==digest
            # Reimport through the real registry as a native cooked character,
            # then remove raw source/GLB and play both direct and registry assets.
            project=base/(name+"-project");project.mkdir();shutil.copy2(src,project/src.name)
            registry=base/(name+"-registry");trust="--strict-isolation" if a.strict else "--trusted-local-project"
            def editor(*args):
                return json.loads(run([sys.executable,ROOT/"tools/scene_asset_editor.py","--store",registry,*args]))
            tools=["--cook",cook,"--player",player]
            r1=editor("import",name.lower(),"--project-root",project,"--source",src.name,*tools,trust,"--native-skeleton","--all-samples")
            assert r1["path"].endswith(".bchar")
            edit_stage=Usd.Stage.Open(str(project/src.name))
            weights=UsdSkel.Animation(edit_stage.GetPrimAtPath("/MorphRoot/Shapes")).GetBlendShapeWeightsAttr()
            weights.Set(Vt.FloatArray([.3,.25]),30);edit_stage.GetRootLayer().Save();edit_stage=None
            r2=editor("reimport",name.lower(),"--project-root",project,*tools,*(() if a.strict else (trust,)))
            history=editor("history",name.lower());assert history["recipe"]["trust"]==("strict" if a.strict else "trusted-local")
            assert r1["asset_id"]==r2["asset_id"] and r1["revision"]!=r2["revision"] and r1["cooked_sha256"]!=r2["cooked_sha256"]
            editor("rollback",name.lower(),r1["revision"])
            resolved=editor("resolve",name.lower());assert resolved["cooked_sha256"]==r1["cooked_sha256"]
            (project/src.name).unlink();src.unlink();shutil.rmtree(out)
            assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in run([player,cooked,"--frames","31"])
            assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in run([player,resolved["path"],"--frames","31"])
            result={"source_sha256":digest,"glb_sha256":meta["frames"][0]["sha256"],"cooked_sha256":sha(cooked),"skins":skin_count,"parts":part_count,"times":len(check),"max_position_m":maxerr[0],"max_normal":maxerr[1],"per_part":per_part,"event_times":events,"logical_override_count":7,"logical_override_max_error":max_override_error}
            result["baked_parity"]=baked_result
            results[name]=result
            if a.output:
                a.output.mkdir(parents=True,exist_ok=True);shutil.copy2(cooked,a.output/cooked.name)
            print(name,result,flush=True)
    if a.output:(a.output/"results.json").write_text(json.dumps(results,indent=2)+"\n",encoding="utf-8")
    print("USD_NATIVE_MIXED PASS",flush=True)
if __name__=="__main__":main()
