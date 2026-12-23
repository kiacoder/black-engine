"""Real OpenUSD source -> editable glTF skin -> Black Engine cooked GPU/CPU asset."""
import argparse,json,math,shutil,sys,tempfile
from pathlib import Path
from usd_skeletal_bake_tests import ROOT,FIX,BRIDGE,run,reference,sha,compare_baked_native
from pxr import Usd,UsdGeom,UsdSkel,Sdf,Vt,Gf

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cook",type=Path,required=True)
    p.add_argument("--player",type=Path,required=True)
    p.add_argument("--strict",action="store_true")
    p.add_argument("--output",type=Path)
    p.add_argument("--cache",type=Path)
    a=p.parse_args()
    cook=a.cook.resolve(strict=True);player=a.player.resolve(strict=True)
    results={}
    with tempfile.TemporaryDirectory(prefix="usd-native-rig-") as tmp:
        base=Path(tmp)
        cases=[]
        for name,joints in (("RiggedSimple",2),("RiggedFigure",19)):
            source=base/(name+".usdz");shutil.copy2(FIX/source.name,source)
            cases.append((name,source,[joints]))
        stage=Usd.Stage.Open(str(FIX/"RiggedFigure.usdz"))
        UsdGeom.SetStageUpAxis(stage,UsdGeom.Tokens.z);UsdGeom.SetStageMetersPerUnit(stage,.01)
        source=base/"FigureZcm.usda";assert stage.Export(str(source));stage=None
        cases.append(("FigureZcm",source,[19]))
        # Derivative tests a genuine secondary four-influence stream on one
        # corner source point, with eight distinct palette indices.
        source=base/"FigureEight.usda"
        stage=Usd.Stage.Open(str(FIX/"RiggedFigure.usdz"))
        assert stage.GetRootLayer().Export(str(source));stage=None
        stage=Usd.Stage.Open(str(source));mesh=next(p for p in stage.Traverse() if p.IsA(UsdGeom.Mesh))
        bind=UsdSkel.BindingAPI(mesh)
        ids=bind.GetJointIndicesPrimvar();weights=bind.GetJointWeightsPrimvar()
        raw_ids=list(ids.Get());raw_weights=list(weights.Get())
        assert ids.GetElementSize()==weights.GetElementSize()==4
        new_ids=[];new_weights=[]
        for i in range(0,len(raw_ids),4):
            new_ids.extend(range(8) if i==0 else raw_ids[i:i+4]+[0]*4)
            new_weights.extend([.125]*8 if i==0 else raw_weights[i:i+4]+[0.]*4)
        ids.SetElementSize(8);weights.SetElementSize(8)
        ids.Set(Vt.IntArray(new_ids));weights.Set(Vt.FloatArray(new_weights))
        # One nonuniform animated joint uses exactly representable midpoint scale.
        anim=next(UsdSkel.Animation(p) for p in stage.Traverse() if p.IsA(UsdSkel.Animation))
        attr=anim.GetScalesAttr();times=attr.GetTimeSamples()
        scales=attr.Get(times[-1]);scales[0]=Gf.Vec3h(1.25,.75,1.);attr.Set(scales,times[-1])
        stage.GetRootLayer().Save();stage=None;mesh=None
        cases.append(("FigureEight",source,[19]))
        # A real USD rig derivative with dense and sparse targets, animated
        # names intentionally reordered, a normal delta and fractional weights.
        source=base/"FigureMorph.usda";shutil.copy2(base/"FigureEight.usda",source)
        stage=Usd.Stage.Open(str(source));mesh=next(p for p in stage.Traverse() if p.IsA(UsdGeom.Mesh))
        bind=UsdSkel.BindingAPI(mesh);points=UsdGeom.Mesh(mesh).GetPointsAttr().Get()
        sparse=UsdSkel.BlendShape.Define(stage,mesh.GetPath().AppendChild("Raise"))
        selected=list(range(0,len(points),3))
        sparse.CreatePointIndicesAttr(Vt.IntArray(selected))
        sparse.CreateOffsetsAttr(Vt.Vec3fArray([Gf.Vec3f(0,.15,.07)]*len(selected)))
        sparse.CreateNormalOffsetsAttr(Vt.Vec3fArray([Gf.Vec3f(.15,0,.03)]*len(selected)))
        dense=UsdSkel.BlendShape.Define(stage,mesh.GetPath().AppendChild("Expand"))
        dense.CreateOffsetsAttr(Vt.Vec3fArray([Gf.Vec3f(.07*float(p[0]),0,.04) for p in points]))
        bind.CreateBlendShapesAttr(Vt.TokenArray(["raise","expand"]))
        bind.CreateBlendShapeTargetsRel().SetTargets([sparse.GetPath(),dense.GetPath()])
        anim=next(UsdSkel.Animation(p) for p in stage.Traverse() if p.IsA(UsdSkel.Animation))
        anim.CreateBlendShapesAttr(Vt.TokenArray(["expand","raise"]))
        weight=anim.CreateBlendShapeWeightsAttr()
        weight.Set(Vt.FloatArray([0.,0.]),0);weight.Set(Vt.FloatArray([.6,.9]),15);weight.Set(Vt.FloatArray([1.,.2]),30)
        stage.GetRootLayer().Save();stage=None;mesh=None
        cases.append(("FigureMorph",source,[19]))
        # Negative mutation cases run before positive sources are removed.
        for label in ("bad_shape_index","duplicate_shape_index","bad_shape_weights","orphan_shape","bake_bad_shape"):
            bad=base/(label+".usda");shutil.copy2(source,bad)
            st=Usd.Stage.Open(str(bad))
            if label in {"bad_shape_index","duplicate_shape_index"}:
                shape=next(UsdSkel.BlendShape(p) for p in st.Traverse() if p.IsA(UsdSkel.BlendShape) and p.GetName()=="Raise")
                indices_attr=shape.GetPointIndicesAttr();v=indices_attr.Get();v[1]=999999 if label=="bad_shape_index" else v[0];indices_attr.Set(v)
            elif label in {"bad_shape_weights","bake_bad_shape"}:
                an=next(UsdSkel.Animation(p) for p in st.Traverse() if p.IsA(UsdSkel.Animation))
                an.GetBlendShapeWeightsAttr().Set(Vt.FloatArray([1.]),15)
            elif label=="orphan_shape":
                UsdSkel.BlendShape.Define(st,"/Orphan")
            st.GetRootLayer().Save();st=None
            digest=sha(bad);dest=base/(label+"-out")
            cmd=[sys.executable,BRIDGE,bad,"--output",dest,"--all-samples","--bake-skeleton" if label=="bake_bad_shape" else "--native-skeleton"]
            if a.strict:cmd.append("--strict-isolation")
            run(cmd,expect=2);assert sha(bad)==digest and not dest.exists()
        print("PASS five blend shape refusal cases",flush=True)
        # Reordered mesh-local palette (strict subset of full skeleton), sparse
        # and reverse-ordered animation, and corrective inbetweens at non-key weights.
        source=base/"FigureMappedInbetween.usda";shutil.copy2(base/"FigureMorph.usda",source)
        stage=Usd.Stage.Open(str(source));mesh=next(p for p in stage.Traverse() if p.IsA(UsdGeom.Mesh))
        skel=next(UsdSkel.Skeleton(p) for p in stage.Traverse() if p.IsA(UsdSkel.Skeleton))
        # Add an independently authored unused joint to guarantee a strict
        # mesh palette subset, rather than only testing a permutation.
        joints=list(skel.GetJointsAttr().Get())+["QualificationUnused"]
        skel.GetJointsAttr().Set(Vt.TokenArray(joints))
        for attr in (skel.GetBindTransformsAttr(),skel.GetRestTransformsAttr()):
            attr.Set(Vt.Matrix4dArray(list(attr.Get())+[Gf.Matrix4d(1.)]))
        bind=UsdSkel.BindingAPI(mesh)
        ids=bind.GetJointIndicesPrimvar();weights=bind.GetJointWeightsPrimvar().Get()
        raw_ids=list(ids.Get());used=sorted({j for j,w in zip(raw_ids,weights) if w>0},reverse=True)
        assert 8<len(used)<len(joints)
        bind.CreateJointsAttr(Vt.TokenArray([joints[j] for j in used]))
        ids.Set(Vt.IntArray([used.index(j) if w>0 else 0 for j,w in zip(raw_ids,weights)]))
        anim=next(UsdSkel.Animation(p) for p in stage.Traverse() if p.IsA(UsdSkel.Animation))
        aj=list(anim.GetJointsAttr().Get());order=[len(aj)-1,7,3,0]
        for attr in (anim.GetTranslationsAttr(),anim.GetRotationsAttr(),anim.GetScalesAttr()):
            for t in attr.GetTimeSamples():
                vals=attr.Get(t);attr.Set(type(vals)([vals[i] for i in order]),t)
        anim.GetJointsAttr().Set(Vt.TokenArray([aj[i] for i in order]))
        sparse=next(UsdSkel.BlendShape(p) for p in stage.Traverse() if p.IsA(UsdSkel.BlendShape) and p.GetName()=="Raise")
        count=len(sparse.GetPointIndicesAttr().Get())
        for label,k,offset in (("negative",-.25,-.035),("mid",.4,.11),("high",1.3,.19)):
            ib=sparse.CreateInbetween(label);ib.SetWeight(k);ib.SetOffsets(Vt.Vec3fArray([Gf.Vec3f(.02,offset,-.01)]*count))
            ib.SetNormalOffsets(Vt.Vec3fArray([Gf.Vec3f(.03,offset*.1,0)]*count))
        dense=next(UsdSkel.BlendShape(p) for p in stage.Traverse() if p.IsA(UsdSkel.BlendShape) and p.GetName()=="Expand")
        count=len(dense.GetOffsetsAttr().Get());ib=dense.CreateInbetween("mid")
        ib.SetWeight(.55);ib.SetOffsets(Vt.Vec3fArray([Gf.Vec3f(0,.01,.06)]*count))
        attr=anim.GetBlendShapeWeightsAttr()
        attr.Set(Vt.FloatArray([0.,-.5]),0);attr.Set(Vt.FloatArray([.6,1.5]),15);attr.Set(Vt.FloatArray([1.,-.1]),30)
        stage.GetRootLayer().Save();stage=None;mesh=None
        cases.append(("FigureMappedInbetween",source,[20]))
        for label in ("bad_mesh_order","duplicate_mesh_order","bad_anim_order","duplicate_anim_order","duplicate_inbetween","reserved_inbetween","wrong_inbetween_size","bake_bad_mapping"):
            bad=base/(label+".usda");shutil.copy2(source,bad);st=Usd.Stage.Open(str(bad))
            if "mesh_order" in label or label=="bake_bad_mapping":
                m=next(p for p in st.Traverse() if p.IsA(UsdGeom.Mesh));attr=UsdSkel.BindingAPI(m).GetJointsAttr();v=attr.Get();v[1]="UNKNOWN" if label in {"bad_mesh_order","bake_bad_mapping"} else v[0];attr.Set(v)
            elif "anim_order" in label:
                an=next(UsdSkel.Animation(p) for p in st.Traverse() if p.IsA(UsdSkel.Animation));attr=an.GetJointsAttr();v=attr.Get();v[1]="UNKNOWN" if label=="bad_anim_order" else v[0];attr.Set(v)
            else:
                sh=next(UsdSkel.BlendShape(p) for p in st.Traverse() if p.IsA(UsdSkel.BlendShape) and p.GetName()=="Raise")
                ib=sh.CreateInbetween("invalid");ib.SetWeight(.4 if label=="duplicate_inbetween" else 1. if label=="reserved_inbetween" else .61)
                ib.SetOffsets(Vt.Vec3fArray([Gf.Vec3f(0,0,0)]*(1 if label=="wrong_inbetween_size" else len(sh.GetPointIndicesAttr().Get()))))
            st.GetRootLayer().Save();st=None;digest=sha(bad);dest=base/(label+"-out")
            cmd=[sys.executable,BRIDGE,bad,"--output",dest,"--all-samples","--bake-skeleton" if label=="bake_bad_mapping" else "--native-skeleton"]
            if a.strict:cmd.append("--strict-isolation")
            run(cmd,expect=2);assert sha(bad)==digest and not dest.exists()
        print("PASS eight mapped rig and inbetween refusal cases",flush=True)

        for name in ("RiggedSimple","RiggedFigure"):
            stage=Usd.Stage.Open(str(FIX/(name+".usdz")))
            assert stage.GetRootLayer().Export(str(base/(name+".usda")))
        stage=None
        layer=Sdf.Layer.CreateNew(str(base/"combined.usda"));layer.subLayerPaths=["RiggedSimple.usda","RiggedFigure.usda"]
        comp=Usd.Stage.Open(layer);comp.SetStartTimeCode(0);comp.SetEndTimeCode(50);comp.SetTimeCodesPerSecond(24)
        UsdGeom.SetStageUpAxis(comp,UsdGeom.Tokens.y);UsdGeom.SetStageMetersPerUnit(comp,1.)
        # Make both independent rigs visible in a single camera: authored
        # root translation and uniform scaling, not post-import placement.
        figure=UsdGeom.Xformable(comp.GetPrimAtPath("/RiggedFigure"))
        figure.AddTranslateOp(opSuffix="qualification").Set(Gf.Vec3d(4.,0.,0.))
        figure.AddScaleOp(opSuffix="qualification").Set(Gf.Vec3f(4.,4.,4.))
        layer.Save()
        source=base/"CombinedFlat.usda";assert comp.Export(str(source));comp=None;layer=None
        cases.append(("CombinedFlat",source,[2,19]))
        for name,source,joints in cases:
            digest=sha(source)
            out=base/(name+"-bridge")
            cmd=[sys.executable,BRIDGE,source,"--output",out,"--native-skeleton","--all-samples"]
            if a.strict:cmd.append("--strict-isolation")
            run(cmd)
            meta=json.loads((out/"manifest.json").read_text())
            assert meta["deformation"]=="usdskel-native-rig" and meta["normal_policy"]=="weighted-joint-inverse-transposes" and len(meta["frames"])==1
            glb=out/meta["frames"][0]["file"]
            import struct
            data=glb.read_bytes();n=struct.unpack_from("<I",data,12)[0];doc=json.loads(data[20:20+n])
            assert sorted(len(s["joints"]) for s in doc["skins"])==joints
            assert len(doc["animations"][0]["channels"])==sum(joints)*3+(1 if name in {"FigureMorph","FigureMappedInbetween"} else 0)
            cooked=base/(name+".bchar")
            receipt=run([cook,"cook",glb,cooked,"--hz","120"])
            assert "exact glTF source tracks" in receipt and f"Skins: {len(joints)}" in receipt
            if name in {"FigureEight","FigureMorph","FigureMappedInbetween"}:
                attrs=doc["meshes"][0]["primitives"][0]["attributes"]
                assert "JOINTS_1" in attrs and "WEIGHTS_1" in attrs and "Max influences: 8" in receipt
            if name=="FigureMorph":
                assert len(doc["meshes"][0]["primitives"][0]["targets"])==2 and doc["meshes"][0]["extras"]["targetNames"]==["raise","expand"]
            times=meta["animation_time_codes"];tcps=meta["time_codes_per_second"]
            if name=="FigureMappedInbetween":
                assert struct.unpack_from("<I",cooked.read_bytes(),8)[0]==5
                forged=base/"forged-v4.bchar";blob=bytearray(cooked.read_bytes())
                struct.pack_into("<I",blob,8,4);forged.write_bytes(blob)
                assert "rejected" in run([cook,"inspect",forged],expect=1).lower()
                forged.unlink()
                assert len(doc["meshes"][0]["primitives"][0]["targets"])==6
                assert len(meta["shape_event_time_codes"])>len(times)
                events=meta["shape_event_time_codes"]
                # Analytic crossing for rise from -0.5 to 1.5 at t=15,
                # including the negative knot, null knot, primary and positive knot.
                for level in (-.25,0,.4,1,1.3):
                    expected=15*(level+.5)/2
                    assert min(abs(t-expected) for t in events)<2e-6
                times=events
            stage=Usd.Stage.Open(str(source));assert stage
            # Validate every authored key and selected fractional samples.
            tests=times+[sum(pair)/2 for pair in zip(times,times[1:])]
            maximum=[0.,0.];usd_normal_delta=0.
            for t in tests:
                seconds=(t-times[0])/tcps
                text=run([cook,"inspect-pose",cooked,format(seconds,".17g")])
                corners=[line.split() for line in text.splitlines() if line.startswith("Corner ")]
                for i,part in enumerate(meta["frames"][0]["parts"]):
                    expected=reference(stage,t,part)
                    usd_normals=reference(stage,t,part)[1]
                    values=[tuple(map(float,line[2:])) for line in corners if int(line[1])==i]
                    assert len(values)==len(expected[0]),(name,t,len(values),len(expected[0]))
                    errors=[max(math.dist(v[k*3:k*3+3],r) for v,r in zip(values,expected[k])) for k in (0,1)]
                    for k in (0,1):maximum[k]=max(maximum[k],errors[k])
                    usd_normal_delta=max(usd_normal_delta,max(math.dist(v[3:],r) for v,r in zip(values,usd_normals)))
                    assert max(errors)<5e-5,(name,t,errors)
            baked_result=None
            if name=="FigureMappedInbetween":
                baked_result=compare_baked_native(source,base/"baked-mapped",cooked,cook,a.cache,lambda st,part,t:reference(st,t,part),a.strict,a.output,meta["shape_event_time_codes"])
            stage=None
            assert sha(source)==digest
            source.unlink();shutil.rmtree(out)
            assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in run([player,cooked,"--frames","31"])
            results[name]={"source_sha256":digest,"glb_sha256":meta["frames"][0]["sha256"],"joints":joints,"samples":len(tests),"max_position_error_m":maximum[0],"max_native_normal_error":maximum[1],"max_usd_normal_delta":usd_normal_delta,"cooked_sha256":sha(cooked),"cooked_bytes":cooked.stat().st_size}
            if baked_result:results[name]["baked_parity"]=baked_result
            if a.output:
                a.output.mkdir(parents=True,exist_ok=True)
                shutil.copy2(cooked,a.output/cooked.name)
            print(name,results[name],flush=True)
        for label in ("index","weight","method","animated_mesh","conflicting_flags"):
            src=base/(label+".usda")
            s=Usd.Stage.Open(str(FIX/"RiggedSimple.usdz"))
            assert s.GetRootLayer().Export(str(src));s=None
            s=Usd.Stage.Open(str(src));mesh=next(p for p in s.Traverse() if p.IsA(UsdGeom.Mesh))
            if label=="index":
                attr=mesh.GetAttribute("primvars:skel:jointIndices");v=attr.Get();v[0]=9999;attr.Set(v)
            elif label=="weight":
                attr=mesh.GetAttribute("primvars:skel:jointWeights");v=attr.Get();v[0]=10.;attr.Set(v)
            elif label=="method":
                mesh.CreateAttribute("primvars:skel:skinningMethod",Sdf.ValueTypeNames.Token).Set("unsupportedSkinningMethod")
            elif label=="animated_mesh":
                attr=mesh.GetAttribute("points");v=attr.Get();attr.Set(v,1);attr.Set(v,2)
            s.GetRootLayer().Save();s=None;mesh=None
            dest=base/("bad-"+label);digest=sha(src)
            cmd=[sys.executable,BRIDGE,src,"--output",dest,"--native-skeleton","--all-samples"]
            if label=="conflicting_flags":cmd.append("--bake-skeleton")
            if a.strict:cmd.append("--strict-isolation")
            run(cmd,expect=2);assert not dest.exists() and sha(src)==digest
        # Real transactional registry import, immutable revision, reimport and rollback.
        project=base/"project";project.mkdir();src=project/"registry.usdz";shutil.copy2(FIX/"RiggedSimple.usdz",src)
        registry=base/"registry"
        def editor(*x):
            return json.loads(run([sys.executable,ROOT/"tools/scene_asset_editor.py","--store",registry,*x]))
        trust="--strict-isolation" if a.strict else "--trusted-local-project"
        tools=["--cook",cook,"--player",player]
        r1=editor("import","rig","--project-root",project,"--source",src.name,*tools,trust,"--native-skeleton","--all-samples")
        assert r1["path"].endswith(".bchar") and r1["overlay_path"].endswith(".bedit")
        h=editor("history","rig")
        assert h["recipe"]["native_skeleton"] and h["revisions"][0]["receipt"]["deformation"]=="usdskel-native-rig"
        shutil.copy2(FIX/"RiggedFigure.usdz",src)
        r2=editor("reimport","rig","--project-root",project,*tools,"--trusted-local-project")
        assert r1["asset_id"]==r2["asset_id"] and r1["revision"]!=r2["revision"] and r1["overlay_path"]!=r2["overlay_path"]
        assert editor("history","rig")["recipe"]==h["recipe"]
        editor("rollback","rig",r1["revision"]);old=editor("resolve","rig")
        src.unlink()
        assert old["cooked_sha256"]==r1["cooked_sha256"]
        assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in run([player,old["path"],"--frames","31"])
        print("PASS five refusal cases and stable native rig reimport/rollback",flush=True)
    if a.output:(a.output/"results.json").write_text(json.dumps(results,indent=2)+"\n")
    print("USD_NATIVE_RIG PASS")
if __name__=="__main__":main()
