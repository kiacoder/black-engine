"""Inherited USD skin attributes: exact effective SDK owners and source oracle."""
import argparse,json,math,shutil,struct,sys,tempfile
from pathlib import Path
from pxr import Gf,Usd,UsdGeom,UsdSkel,Vt,Sdf
from usd_inherited_normals_tests import make as make_normals,check,expected
from usd_skeletal_bake_tests import ROOT,BRIDGE,run,sha,compare_baked_native

FIELDS=("skel:joints","primvars:skel:jointIndices","primvars:skel:jointWeights","primvars:skel:geomBindTransform")
METHOD="primvars:skel:skinningMethod"
def move_attr(stage,source,dest,name):
    attr=source.GetAttribute(name)
    assert attr and attr.HasAuthoredValueOpinion()
    UsdSkel.BindingAPI.Apply(dest)
    assert Sdf.CopySpec(stage.GetRootLayer(),attr.GetPath(),stage.GetRootLayer(),dest.GetPath().AppendProperty(name))
    assert source.RemoveProperty(name)

def fixture(path,split,inherit):
    morph,_=make_normals(path,not split);st=Usd.Stage.Open(str(path))
    main=st.GetPrimAtPath(morph);root=main.GetParent();marker=st.GetPrimAtPath(root.GetPath().AppendChild("RigidMarker"))
    if split:
        vertex=UsdGeom.Xform.Define(st,root.GetPath().AppendChild("VertexCarrier")).GetPrim()
        constant=UsdGeom.Xform.Define(st,root.GetPath().AppendChild("ConstantCarrier")).GetPrim()
        for source,dest in ((main,vertex),(marker,constant)):
            edit=Usd.NamespaceEditor(st)
            assert edit.MovePrimAtPath(source.GetPath(),dest.GetPath().AppendChild(source.GetName()))
            assert edit.CanApplyEdits() and edit.ApplyEdits()
        main=st.GetPrimAtPath(vertex.GetPath().AppendChild("Proxy_1"));marker=st.GetPrimAtPath(constant.GetPath().AppendChild("RigidMarker"))
        duplicate=constant.GetPath().AppendChild("RigidMarkerSecond")
        assert Sdf.CopySpec(st.GetRootLayer(),marker.GetPath(),st.GetRootLayer(),duplicate)
        second=st.GetPrimAtPath(duplicate)
        b=UsdSkel.BindingAPI(second).GetGeomBindTransformAttr()
        mat=b.Get();mat.SetTranslateOnly(Gf.Vec3d(-1.1,.4,.3));b.Set(mat)
        meshes=[main,marker,second]
    else:meshes=[main,marker]
    for mp in meshes:UsdSkel.BindingAPI(mp).CreateSkinningMethodAttr().Set("classicLinear")
    owners={}
    if inherit:
        if split:
            for name in FIELDS[:2]:move_attr(st,main,root,name)
            for name in FIELDS[2:]:move_attr(st,main,vertex,name)
            for name in FIELDS:move_attr(st,marker,constant,name)
            for name in FIELDS[:3]:assert second.RemoveProperty(name)
        else:
            for name in FIELDS:move_attr(st,main,root,name)
        UsdSkel.BindingAPI.Apply(root).CreateSkinningMethodAttr().Set("classicLinear")
        for mp in meshes:assert mp.RemoveProperty(METHOD)
    for mp in meshes:
        owners[str(mp.GetPath())]={}
        for name in (*FIELDS,METHOD):
            p=mp
            while p and not p.IsPseudoRoot():
                attr=p.GetAttribute(name)
                if attr and attr.IsAuthored():owners[str(mp.GetPath())][name]=str(attr.GetPath());break
                p=p.GetParent()
    morph=str(main.GetPath())
    st.GetRootLayer().Save();st=None
    return morph,owners

def audit(st,owners):
    cache=UsdSkel.Cache()
    for p in st.Traverse():
        if p.IsA(UsdSkel.Root):assert cache.Populate(UsdSkel.Root(p),Usd.PrimDefaultPredicate)
    counts={}
    for path,fields in owners.items():
        prim=st.GetPrimAtPath(path);q=cache.GetSkinningQuery(prim);assert q and q.HasJointInfluences()
        actual={FIELDS[1]:q.GetJointIndicesPrimvar().GetAttr(),FIELDS[2]:q.GetJointWeightsPrimvar().GetAttr(),FIELDS[3]:q.GetGeomBindTransformAttr(),METHOD:q.GetSkinningMethodAttr()}
        assert all(str(attr.GetPath())==fields[name] for name,attr in actual.items())
        palette=st.GetAttributeAtPath(fields[FIELDS[0]]).Get()
        assert list(q.GetJointOrder())==list(palette)
        pcount=len(UsdGeom.Mesh(prim).GetPointsAttr().Get());width=q.GetNumInfluencesPerComponent()
        ids,w=q.ComputeVaryingJointInfluences(pcount,Usd.TimeCode(0))
        raw_i=list(st.GetAttributeAtPath(fields[FIELDS[1]]).Get());raw_w=list(st.GetAttributeAtPath(fields[FIELDS[2]]).Get())
        if str(q.GetInterpolation())=="constant":raw_i*=pcount;raw_w*=pcount
        assert list(ids)==raw_i and list(w)==raw_w and len(ids)==len(w)==width*pcount
        counts[path]={"points":pcount,"width":width,"rows":pcount,"interp":str(q.GetInterpolation()),"owners":fields}
    return counts

def registry_check(base,cook,player,strict):
    project=base/"project";project.mkdir();src=project/"asset.usda";store=base/"registry"
    fixture(src,True,False);h1=sha(src)
    trust="--strict-isolation" if strict else "--trusted-local-project"
    def editor(*x,expect=0):
        out=run([sys.executable,ROOT/"tools/scene_asset_editor.py","--store",store,*x],expect=expect)
        return json.loads(out) if expect==0 else out
    exe=["--cook",cook,"--player",player]
    reimport_trust=[] if strict else [trust]
    first=editor("import","inherited","--project-root",project,"--source",src.name,*exe,trust,"--native-skeleton","--all-samples")
    morph,owners=fixture(src,True,True);h2=sha(src);assert h1!=h2
    second=editor("reimport","inherited","--project-root",project,*exe,*reimport_trust)
    assert first["asset_id"]==second["asset_id"] and first["revision"]!=second["revision"]
    assert first["cooked_sha256"]==second["cooked_sha256"] and first["overlay_path"]==second["overlay_path"]
    hist=editor("history","inherited")
    assert [r["source_identity"]["sha256"] for r in hist["revisions"]]==[h1,h2]
    st=Usd.Stage.Open(str(src));st.GetAttributeAtPath(owners[morph][FIELDS[3]]).Set(Gf.Matrix4d(0.))
    st.GetRootLayer().Save();st=None
    bad=sha(src)
    editor("reimport","inherited","--project-root",project,*exe,*reimport_trust,expect=2)
    assert sha(src)==bad and editor("resolve","inherited")["revision"]==second["revision"]
    src.unlink();editor("rollback","inherited",first["revision"]);old=editor("resolve","inherited")
    assert old["cooked_sha256"]==first["cooked_sha256"] and old["overlay_path"]==first["overlay_path"]
    assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in run([player,old["path"],"--frames","31"])
    return {"stable_asset_id":True,"distinct_source_revisions":True,"identical_cooked_and_overlay":True,
            "invalid_reimport_retains_active":True,"source_free_rollback":True,"cooked_sha256":old["cooked_sha256"]}

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cook",type=Path,required=True);parser.add_argument("--player",type=Path,required=True)
    parser.add_argument("--cache",type=Path);parser.add_argument("--strict",action="store_true");parser.add_argument("--output",type=Path)
    parser.add_argument("--registry-only",action="store_true")
    a=parser.parse_args();cook=a.cook.resolve(strict=True);player=a.player.resolve(strict=True);results={}
    with tempfile.TemporaryDirectory(prefix="usd-inherited-attributes-") as work:
        base=Path(work)
        if a.registry_only:
            result=registry_check(base,cook,player,a.strict)
            if a.output:
                a.output.mkdir(parents=True,exist_ok=True)
                (a.output/"registry.json").write_text(json.dumps(result,indent=2))
            print("PASS registry",result,flush=True)
            return
        def bridge(src,out,mode="--native-skeleton",expect=0):
            cmd=[sys.executable,BRIDGE,src,"--output",out,mode,"--all-samples"]
            if a.strict:cmd.append("--strict-isolation")
            return run(cmd,expect=expect)
        for label,split in (("RootInheritedVertex",False),("SplitVertexConstant",True)):
            src=base/(label+".usda");morph,owners=fixture(src,split,True);digest=sha(src);out=base/(label+"-bridge")
            st=Usd.Stage.Open(str(src));audited=audit(st,owners)
            assert any(q["interp"]=="constant" for q in audited.values()) and any(q["width"]==8 for q in audited.values())
            assert sum(1 for path,fields in owners.items() for name,owner in fields.items() if not owner.startswith(path+"."))==(6 if not split else 14)
            bridge(src,out);meta=json.loads((out/"manifest.json").read_text())
            glb=out/meta["frames"][0]["file"];data=glb.read_bytes();doc=json.loads(data[20:20+struct.unpack_from("<I",data,12)[0]])
            assert len(doc["skins"])==1
            cooked=base/(label+".bchar");run([cook,"cook",glb,cooked,"--hz","120"])
            control=base/(label+"-direct.usda");fixture(control,split,False)
            co=base/(label+"-direct");bridge(control,co);cm=json.loads((co/"manifest.json").read_text())
            assert sha(glb)==sha(co/cm["frames"][0]["file"]),"attribute inheritance changed emitted geometry/rig"
            tcps=meta["time_codes_per_second"];first=meta["animation_time_codes"][0]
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
            st=None;bad_cases={}
            for typ in ("blockedWeight","badPalette","wrongWidth","wrongRows","singularBind","dqsMethod","orphanAttribute","animatedWeight","badWeight","badIndex"):
                bad=base/(label+"-"+typ+".usda");shutil.copy2(src,bad);st=Usd.Stage.Open(str(bad))
                mesh=st.GetPrimAtPath(morph);api=UsdSkel.BindingAPI(mesh)
                field=owners[morph]
                if typ=="blockedWeight":api.CreateJointWeightsAttr().Block()
                elif typ=="badPalette":
                    a1=st.GetAttributeAtPath(field[FIELDS[0]]);p=list(a1.Get());p[0]="MissingJoint";a1.Set(Vt.TokenArray(p))
                elif typ=="wrongWidth":UsdGeom.Primvar(st.GetAttributeAtPath(field[FIELDS[2]])).SetElementSize(4)
                elif typ=="wrongRows":st.GetAttributeAtPath(field[FIELDS[2]]).Set(Vt.FloatArray([1.]))
                elif typ=="singularBind":st.GetAttributeAtPath(field[FIELDS[3]]).Set(Gf.Matrix4d(0.))
                elif typ=="dqsMethod":st.GetAttributeAtPath(field[METHOD]).Set("unsupportedSkinningMethod")
                elif typ=="orphanAttribute":
                    orphan=UsdGeom.Xform.Define(st,"/OrphanBinding").GetPrim()
                    UsdSkel.BindingAPI.Apply(orphan).CreateGeomBindTransformAttr().Set(Gf.Matrix4d(1.))
                elif typ=="animatedWeight":
                    ww=st.GetAttributeAtPath(field[FIELDS[2]]);ww.Set(ww.Get(),10)
                elif typ=="badWeight":
                    ww=st.GetAttributeAtPath(field[FIELDS[2]]);v=list(ww.Get());v[0]=-.5;ww.Set(Vt.FloatArray(v))
                else:
                    ii=st.GetAttributeAtPath(field[FIELDS[1]]);v=list(ii.Get());v[0]=999;ii.Set(Vt.IntArray(v))
                st.GetRootLayer().Save();st=None;h=sha(bad)
                for mode in ("--native-skeleton","--bake-skeleton"):
                    dest=base/(bad.stem+mode);msg=bridge(bad,dest,mode,2)
                    assert not dest.exists() and sha(bad)==h
                    bad_cases[typ+mode]=msg.strip().splitlines()[-1]
            assert sha(src)==digest
            if a.output:
                a.output.mkdir(parents=True,exist_ok=True)
                shutil.copy2(cooked,a.output/cooked.name);shutil.copy2(src,a.output/src.name)
            src.unlink();shutil.rmtree(out)
            play=run([player,cooked,"--frames","31"]);assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in play
            result={"effective_attributes":audited,"native_pose_times":len(ts),"edit_count":6,"compared_native_corners":corners,
                    "max_pose_position_m":errors[0],"max_pose_normal":errors[1],"edit_error":edit,"direct_binding_glb_equal":True,
                    "baked":baked,"glb_sha256":sha(co/cm["frames"][0]["file"]),"cooked_sha256":sha(cooked),"negative_cases":bad_cases,
                    "player_tail":play[-300:]}
            results[label]=result
            print("PASS",label,json.dumps(result),flush=True)
        registry=registry_check(base,cook,player,a.strict)
        print("PASS registry",registry,flush=True)
    if a.output:
        (a.output/"results.json").write_text(json.dumps(results,indent=2))
        (a.output/"registry.json").write_text(json.dumps(registry,indent=2))
if __name__=="__main__":main()
