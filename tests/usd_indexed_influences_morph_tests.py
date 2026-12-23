"""Indexed influence-row primvars and inherited morph-only animation."""
import argparse,json,math,shutil,struct,sys,tempfile
from pathlib import Path
from pxr import Gf,Usd,UsdGeom,UsdShade,UsdSkel,Vt,Sdf
from usd_inherited_skin_attributes_tests import fixture as skin_fixture,FIELDS
from usd_mixed_native_tests import build_morph,oracle
from usd_skeletal_bake_tests import ROOT,BRIDGE,run,sha,reference,compare_baked_native

MORPHS=("/MorphRoot/Carrier/Face","/MorphRoot/Carrier/FaceTwin","/MorphRoot/Carrier/FaceOverride")
def index_pv(pv):
    raw=list(pv.Get());width=pv.GetElementSize()
    rows=[tuple(raw[i:i+width]) for i in range(0,len(raw),width)]
    table=list(dict.fromkeys(reversed(rows)));ix={row:i for i,row in enumerate(table)}
    pv.Set(type(pv.Get())([v for row in table for v in row]))
    pv.SetIndices(Vt.IntArray([ix[row] for row in rows]))
    assert list(pv.ComputeFlattened())==raw

def morphs(stage,inherit):
    m=build_morph(stage,True);p=m.GetPrim();parent=p.GetParent()
    for name in ("FaceTwin","FaceOverride"):
        dest=parent.GetPath().AppendChild(name)
        assert Sdf.CopySpec(stage.GetRootLayer(),p.GetPath(),stage.GetRootLayer(),dest)
        geo=UsdGeom.Xformable(stage.GetPrimAtPath(dest))
        geo.AddTranslateOp(opSuffix="separation").Set(Gf.Vec3d(-1.3,0,.4) if name=="FaceTwin" else Gf.Vec3d(1.3,0,.3))
    original=UsdSkel.BindingAPI(p).GetAnimationSourceRel().GetTargets()[0]
    other=Sdf.Path("/MorphRoot/OverrideShapes")
    assert Sdf.CopySpec(stage.GetRootLayer(),original,stage.GetRootLayer(),other)
    a=UsdSkel.Animation(stage.GetPrimAtPath(other))
    for t,weights in ((0,[-.3,.2]),(15,[1.15,.6]),(30,[.35,0.])):
        a.GetBlendShapeWeightsAttr().Set(Vt.FloatArray(weights),t)
    override=UsdSkel.BindingAPI(stage.GetPrimAtPath(MORPHS[2]))
    override.GetAnimationSourceRel().SetTargets([other])
    if inherit:
        UsdSkel.BindingAPI.Apply(parent).CreateAnimationSourceRel().SetTargets([original])
        for path in MORPHS[:2]:assert stage.GetPrimAtPath(path).RemoveProperty("skel:animationSource")
    return [str(original),str(original),str(other)]

def fixture(path,kind,compressed):
    if kind=="PureInheritedMorph":
        stage=Usd.Stage.CreateNew(str(path));morph=None;owners={}
        stage.SetStartTimeCode(0);stage.SetEndTimeCode(30);stage.SetTimeCodesPerSecond(24)
        UsdGeom.SetStageUpAxis(stage,UsdGeom.Tokens.y);UsdGeom.SetStageMetersPerUnit(stage,1.)
    else:
        morph,owners=skin_fixture(path,kind!="RootIndexed",True)
        stage=Usd.Stage.Open(str(path))
    if compressed and owners:
        seen=set()
        for fs in owners.values():
            for name in (FIELDS[1:2] if kind=="RootIndexed" else FIELDS[1:3]):
                attr=stage.GetAttributeAtPath(fs[name])
                if str(attr.GetPath()) in seen:continue
                seen.add(str(attr.GetPath()));index_pv(UsdGeom.Primvar(attr))
    if kind in {"PureInheritedMorph","MixedIndexedMorph"}:anim_paths=morphs(stage,compressed)
    else:anim_paths=[]
    stage.GetRootLayer().Save();stage=None
    return morph,owners,anim_paths

def audit(stage,owners,anim_paths):
    cache=UsdSkel.Cache()
    for p in stage.Traverse():
        if p.IsA(UsdSkel.Root):assert cache.Populate(UsdSkel.Root(p),Usd.PrimDefaultPredicate)
    accesses={}
    for path,fields in owners.items():
        prim=stage.GetPrimAtPath(path);q=cache.GetSkinningQuery(prim);assert q and q.HasJointInfluences()
        width=q.GetNumInfluencesPerComponent();points=len(UsdGeom.Mesh(prim).GetPointsAttr().Get());rows=[]
        for name,pv in ((FIELDS[1],q.GetJointIndicesPrimvar()),(FIELDS[2],q.GetJointWeightsPrimvar())):
            assert str(pv.GetAttr().GetPath())==fields[name]
            values=list(pv.Get());index=list(pv.GetIndices()) if pv.IsIndexed() else []
            flattened=[values[ix*width+k] for ix in index for k in range(width)] if pv.IsIndexed() else values
            assert list(pv.ComputeFlattened())==flattened
            if str(q.GetInterpolation())=="constant":flattened*=points
            rows.append((flattened,{"indexed":pv.IsIndexed(),"table_rows":len(values)//width,"index_count":len(index),"points":points,"width":width,"owner":fields[name]}))
        ids,w=q.ComputeVaryingJointInfluences(points,Usd.TimeCode(0))
        assert list(ids)==rows[0][0] and list(w)==rows[1][0]
        accesses[path]={"indices":rows[0][1],"weights":rows[1][1]}
    for path,anim in zip(MORPHS,anim_paths):
        p=stage.GetPrimAtPath(path);api=UsdSkel.BindingAPI(p);q=cache.GetSkinningQuery(p)
        assert q and not q.HasJointInfluences() and not api.GetInheritedSkeleton()
        assert str(api.GetInheritedAnimationSource().GetPath())==anim
    return accesses

def expected(stage,part,t,over_path=None,override=None):
    prim=stage.GetPrimAtPath(part)
    if prim.IsA(UsdGeom.Subset):
        mesh=UsdGeom.Mesh(prim.GetParent());faces=list(UsdGeom.Subset(prim).GetIndicesAttr().Get())
    else:
        mesh=UsdGeom.Mesh(prim);excluded=set()
        for subset in UsdShade.MaterialBindingAPI(prim).GetMaterialBindSubsets():
            excluded.update(subset.GetIndicesAttr().Get())
        faces=[i for i in range(len(mesh.GetFaceVertexCountsAttr().Get())) if i not in excluded]
    path=str(mesh.GetPath());ov=override if path==over_path else None
    if UsdSkel.BindingAPI(mesh.GetPrim()).GetInheritedSkeleton():p,n=reference(stage,t,path,override=ov)
    else:p,n=oracle(stage,path,t,override=ov)
    return [[arr[i*3+j] for i in faces for j in range(3)] for arr in (p,n)]

def check(st,parts,txt,t,path=None,override=None):
    rows=[line.split() for line in txt.splitlines() if line.startswith("Corner ")]
    errors=[0.,0.]
    for i,name in enumerate(parts):
        want=expected(st,name,t,path,override);got=[tuple(map(float,x[2:])) for x in rows if int(x[1])==i]
        assert len(got)==len(want[0]),(name,t)
        for k,r in enumerate(want):
            e=max(math.dist(a[3*k:3*k+3],b) for a,b in zip(got,r));assert e<5e-5,(name,t,k,e)
            errors[k]=max(errors[k],e)
    return errors,len(rows)

def registry_check(base,cook,player,strict):
    project=base/"project";project.mkdir();src=project/"asset.usda";store=base/"registry"
    fixture(src,"MixedIndexedMorph",False);h1=sha(src)
    trust="--strict-isolation" if strict else "--trusted-local-project"
    exe=["--cook",cook,"--player",player];reimport_trust=[] if strict else [trust]
    def editor(*x,expect=0):
        out=run([sys.executable,ROOT/"tools/scene_asset_editor.py","--store",store,*x],expect=expect)
        return json.loads(out) if expect==0 else out
    first=editor("import","indexed","--project-root",project,"--source",src.name,*exe,trust,"--native-skeleton","--all-samples")
    morph,owners,_=fixture(src,"MixedIndexedMorph",True);h2=sha(src);assert h1!=h2
    second=editor("reimport","indexed","--project-root",project,*exe,*reimport_trust)
    assert first["asset_id"]==second["asset_id"] and first["revision"]!=second["revision"]
    assert first["cooked_sha256"]==second["cooked_sha256"] and first["overlay_path"]==second["overlay_path"]
    hist=editor("history","indexed")
    assert [r["source_identity"]["sha256"] for r in hist["revisions"]]==[h1,h2]
    st=Usd.Stage.Open(str(src));pv=UsdGeom.Primvar(st.GetAttributeAtPath(owners[morph][FIELDS[2]]))
    ix=list(pv.GetIndices());ix[0]=99999;pv.SetIndices(Vt.IntArray(ix));st.GetRootLayer().Save();st=None
    bad=sha(src);editor("reimport","indexed","--project-root",project,*exe,*reimport_trust,expect=2)
    assert sha(src)==bad and editor("resolve","indexed")["revision"]==second["revision"]
    src.unlink();editor("rollback","indexed",first["revision"]);old=editor("resolve","indexed")
    assert old["cooked_sha256"]==first["cooked_sha256"] and old["overlay_path"]==first["overlay_path"]
    assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in run([player,old["path"],"--frames","31"])
    return {"stable_asset_id":True,"distinct_source_revisions":True,"identical_cooked_and_overlay":True,
            "invalid_index_reimport_retains_active":True,"source_free_rollback":True,"cooked_sha256":old["cooked_sha256"]}

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cook",type=Path,required=True);parser.add_argument("--player",type=Path,required=True)
    parser.add_argument("--cache",type=Path);parser.add_argument("--strict",action="store_true");parser.add_argument("--output",type=Path)
    parser.add_argument("--case",choices=("RootIndexed","SplitIndexed","PureInheritedMorph","MixedIndexedMorph"))
    parser.add_argument("--registry-only",action="store_true")
    a=parser.parse_args();cook=a.cook.resolve(strict=True);player=a.player.resolve(strict=True);results={}
    with tempfile.TemporaryDirectory(prefix="usd-indexed-influences-") as work:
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
        for kind in ("RootIndexed","SplitIndexed","PureInheritedMorph","MixedIndexedMorph"):
            if a.case and a.case!=kind:continue
            src=base/(kind+".usda");morph,owners,anim_paths=fixture(src,kind,True);digest=sha(src);out=base/(kind+"-bridge")
            st=Usd.Stage.Open(str(src));audited=audit(st,owners,anim_paths)
            bridge(src,out);meta=json.loads((out/"manifest.json").read_text())
            glb=out/meta["frames"][0]["file"];data=glb.read_bytes();doc=json.loads(data[20:20+struct.unpack_from("<I",data,12)[0]])
            assert len(doc.get("skins",[]))==int(bool(morph))
            if anim_paths:
                assert all(any(n.get("name")==p and "mesh" in n and "skin" not in n for n in doc["nodes"]) for p in MORPHS)
            cooked=base/(kind+".bchar");run([cook,"cook",glb,cooked,"--hz","120"])
            control=base/(kind+"-control.usda");fixture(control,kind,False)
            co=base/(kind+"-control");bridge(control,co);cm=json.loads((co/"manifest.json").read_text())
            assert sha(glb)==sha(co/cm["frames"][0]["file"]),"equivalent direct/expanded source emitted different GLB"
            tcps=meta["time_codes_per_second"];first=meta["animation_time_codes"][0]
            ts=sorted(set(meta["shape_event_time_codes"]+[i*1.25 for i in range(25)]))
            errors=[0.,0.];corners=0
            for t in ts:
                e,n=check(st,meta["frames"][0]["parts"],run([cook,"inspect-pose",cooked,str((t-first)/tcps)]),t)
                errors=[max(x,y) for x,y in zip(errors,e)];corners+=n
            edit=[0.,0.];edits=0
            for path in ([morph] if morph else [])+(list(MORPHS) if anim_paths else []):
                target=next(i for i,v in enumerate(doc["nodes"]) if v.get("name")==path and "mesh" in v)
                for w in (-.2,0.,.4,.75,1.,1.3):
                    t=12.5;txt=run([cook,"inspect-morph",cooked,str((t-first)/tcps),str(target),"1",str(w)])
                    e,n=check(st,meta["frames"][0]["parts"],txt,t,path,("stretch",w))
                    edit=[max(x,y) for x,y in zip(edit,e)];corners+=n;edits+=1
            baked=compare_baked_native(src,base/(kind+"-baked"),cooked,cook,a.cache,
                  lambda stage,part,t:expected(stage,part,t),a.strict,a.output,meta["shape_event_time_codes"],verify_cache_parts=True)
            st=None;bad_cases={}
            types=[]
            if kind in {"RootIndexed","SplitIndexed"}:types=["badIndex","negativeIndex","indexCardinality","badTableWidth","unauthoredIndex","blockedIndex","animatedIndex","orphanIndex"]
            if kind=="SplitIndexed":types+=["weightIndex","weightIndexCount","unusedBadWeight"]
            if anim_paths:types+=["invalidInheritedAnimation","emptyOverride","wrongTypeOverride","ambiguousOverride","orphanAnimation"]
            for typ in types:
                bad=base/(kind+"-"+typ+".usda");shutil.copy2(src,bad);st=Usd.Stage.Open(str(bad))
                if typ in {"badIndex","negativeIndex","indexCardinality","badTableWidth","unauthoredIndex","blockedIndex","animatedIndex","orphanIndex","weightIndex","weightIndexCount","unusedBadWeight"}:
                    attr=st.GetAttributeAtPath(owners[morph][FIELDS[2] if typ in {"weightIndex","weightIndexCount","unusedBadWeight"} else FIELDS[1]]);pv=UsdGeom.Primvar(attr)
                    vals=list(pv.GetIndices())
                    if typ in {"badIndex","weightIndex"}:vals[0]=99999;pv.SetIndices(Vt.IntArray(vals))
                    elif typ=="negativeIndex":vals[0]=-1;pv.SetIndices(Vt.IntArray(vals))
                    elif typ in {"indexCardinality","weightIndexCount"}:pv.SetIndices(Vt.IntArray(vals[:-1]))
                    elif typ=="badTableWidth":pv.Set(Vt.IntArray(list(pv.Get())[:-1]))
                    elif typ=="unauthoredIndex":pv.SetUnauthoredValuesIndex(vals[0])
                    elif typ=="blockedIndex":pv.GetIndicesAttr().Block()
                    elif typ=="animatedIndex":pv.GetIndicesAttr().Set(Vt.IntArray(vals),10)
                    elif typ=="unusedBadWeight":pv.Set(Vt.FloatArray(list(pv.Get())+[-1.]*pv.GetElementSize()))
                    else:
                        p=UsdGeom.Xform.Define(st,"/OrphanIndex").GetPrim();UsdSkel.BindingAPI.Apply(p)
                        p.CreateAttribute("primvars:skel:jointIndices:indices",Sdf.ValueTypeNames.IntArray).Set(Vt.IntArray([0]))
                else:
                    p=st.GetPrimAtPath(MORPHS[0]);api=UsdSkel.BindingAPI(p);parent=UsdSkel.BindingAPI(p.GetParent())
                    if typ=="invalidInheritedAnimation":parent.GetAnimationSourceRel().SetTargets(["/Missing"])
                    elif typ=="emptyOverride":api.CreateAnimationSourceRel().SetTargets([])
                    elif typ=="wrongTypeOverride":api.CreateAnimationSourceRel().SetTargets([p.GetPath()])
                    elif typ=="ambiguousOverride":api.CreateAnimationSourceRel().SetTargets([anim_paths[0],anim_paths[-1]])
                    else:
                        orphan=UsdGeom.Xform.Define(st,"/OrphanMorphBinding")
                        UsdSkel.BindingAPI.Apply(orphan.GetPrim()).CreateAnimationSourceRel().SetTargets([anim_paths[0]])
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
            result={"indexed_accesses":audited,"morph_animations":dict(zip(MORPHS,anim_paths)),"native_pose_times":len(ts),"edit_count":edits,"compared_native_corners":corners,
                    "max_pose_position_m":errors[0],"max_pose_normal":errors[1],"edit_error":edit,"control_glb_equal":True,
                    "baked":baked,"glb_sha256":sha(co/cm["frames"][0]["file"]),"cooked_sha256":sha(cooked),"negative_cases":bad_cases,
                    "player_tail":play[-300:]}
            results[kind]=result;print("PASS",kind,json.dumps(result),flush=True)
        if not a.case:
            registry=registry_check(base,cook,player,a.strict)
            print("PASS registry",registry,flush=True)
            if a.output:(a.output/"registry.json").write_text(json.dumps(registry,indent=2))
    if a.output:(a.output/"results.json").write_text(json.dumps(results,indent=2))
if __name__=="__main__":main()
