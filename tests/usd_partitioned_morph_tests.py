"""Material-partitioned USD source meshes share one editable logical morph state."""
import argparse,json,math,shutil,struct,sys,tempfile
from pathlib import Path
from pxr import Gf,Usd,UsdGeom,UsdShade,UsdSkel,Vt,Sdf
from usd_skeletal_bake_tests import ROOT,FIX,BRIDGE,run,reference,sha,compare_baked_native
from usd_mixed_native_tests import build_morph,oracle

def material(stage,name,color):
    UsdGeom.Scope.Define(stage,"/Materials")
    path="/Materials/"+name
    m=UsdShade.Material.Define(stage,path)
    shader=UsdShade.Shader.Define(stage,path+"/Surface")
    shader.CreateIdAttr("UsdPreviewSurface")
    shader.CreateInput("diffuseColor",Sdf.ValueTypeNames.Color3f).Set(Gf.Vec3f(*color))
    shader.CreateInput("roughness",Sdf.ValueTypeNames.Float).Set(.65)
    m.CreateSurfaceOutput().ConnectToSource(shader.ConnectableAPI(),"surface")
    return m

def partition(stage,mesh):
    n=len(mesh.GetFaceVertexCountsAttr().Get())
    assert n>=12 and all(c==3 for c in mesh.GetFaceVertexCountsAttr().Get())
    api=UsdShade.MaterialBindingAPI.Apply(mesh.GetPrim())
    api.Bind(material(stage,"BaseGreen",(.035,.67,.06)))
    # Mark interleaved triangles, leaving an explicit residual/base part.
    # All parts share original source vertices and the same shape lanes.
    for name,color,start in (("RedFaces",(.8,.025,.02),0),("BlueFaces",(.04,.12,.8),1)):
        subset=api.CreateMaterialBindSubset(name,Vt.IntArray(list(range(start,n,3))))
        UsdShade.MaterialBindingAPI.Apply(subset.GetPrim()).Bind(material(stage,name,color))
    api.SetMaterialBindSubsetsFamilyType(UsdGeom.Tokens.nonOverlapping)

def rig_morph(stage):
    mesh=next(UsdGeom.Mesh(p) for p in stage.Traverse() if p.IsA(UsdGeom.Mesh))
    api=UsdSkel.BindingAPI(mesh.GetPrim())
    pts=mesh.GetPointsAttr().Get()
    a=UsdSkel.BlendShape.Define(stage,mesh.GetPath().AppendChild("Stretch"))
    ids=list(range(0,len(pts),2))
    a.CreatePointIndicesAttr(ids)
    a.CreateOffsetsAttr([Gf.Vec3f(.03,.35,.08)]*len(ids))
    a.CreateNormalOffsetsAttr([Gf.Vec3f(.06,.015,.04)]*len(ids))
    mid=a.CreateInbetween("mid");mid.SetWeight(.4)
    mid.SetOffsets([Gf.Vec3f(.05,.12,.08)]*len(ids))
    mid.SetNormalOffsets([Gf.Vec3f(.01,.04,.05)]*len(ids))
    b=UsdSkel.BlendShape.Define(stage,mesh.GetPath().AppendChild("Squash"))
    b.CreateOffsetsAttr([Gf.Vec3f(float(p[0])*.08,.03,0) for p in pts])
    api.CreateBlendShapesAttr(["squash","stretch"])
    api.CreateBlendShapeTargetsRel().SetTargets([b.GetPath(),a.GetPath()])
    anim=next(UsdSkel.Animation(p) for p in stage.Traverse() if p.IsA(UsdSkel.Animation))
    anim.CreateBlendShapesAttr(["stretch","squash"])
    w=anim.CreateBlendShapeWeightsAttr()
    w.Set(Vt.FloatArray([0.,.1]),0);w.Set(Vt.FloatArray([.9,.7]),15);w.Set(Vt.FloatArray([.2,0.]),30)
    return mesh

def build(path,rig):
    if rig:
        stage=Usd.Stage.Open(str(FIX/"RiggedFigure.usdz"))
        assert stage.GetRootLayer().Export(str(path));stage=None
        stage=Usd.Stage.Open(str(path));mesh=rig_morph(stage)
    else:
        stage=Usd.Stage.CreateNew(str(path));mesh=build_morph(stage,True)
    partition(stage,mesh)
    other=build_morph(stage,False,"/IndependentMorph")
    # Same driver names on an unrelated source node must stay independent.
    other.GetPrim().GetParent().GetAttribute("xformOp:translate").Set(Gf.Vec3d(-1.5,.4,.1))
    stage.SetStartTimeCode(0);stage.SetEndTimeCode(30);stage.SetTimeCodesPerSecond(24)
    UsdGeom.SetStageUpAxis(stage,UsdGeom.Tokens.y);UsdGeom.SetStageMetersPerUnit(stage,1.)
    stage.GetRootLayer().Save();return str(mesh.GetPath())

def part_faces(stage,part):
    prim=stage.GetPrimAtPath(part)
    if prim.IsA(UsdGeom.Subset):
        mesh=UsdGeom.Mesh(prim.GetParent());faces=list(UsdGeom.Subset(prim).GetIndicesAttr().Get())
    else:
        mesh=UsdGeom.Mesh(prim)
        excluded=set()
        for subset in UsdShade.MaterialBindingAPI(prim).GetMaterialBindSubsets():
            excluded.update(subset.GetIndicesAttr().Get())
        faces=[i for i in range(len(mesh.GetFaceVertexCountsAttr().Get())) if i not in excluded]
    return mesh,faces

def expected_part(stage,part,t,source,override=None):
    mesh,faces=part_faces(stage,part)
    path=str(mesh.GetPath())
    use=override if path==source else None
    if UsdSkel.BindingAPI(mesh.GetPrim()).GetSkeletonRel().IsAuthored():
        p,n=reference(stage,t,path,override=use)
    else:
        p,n=oracle(stage,path,t,use)
    # Both independent oracles return full original triangle order, including winding.
    return [[arr[i*3+j] for i in faces for j in range(3)] for arr in (p,n)]

def seam_check(stage,meta,source,text):
    actual=corners(text);seen={};shared=set();worst=0.
    for i,part in enumerate(meta["frames"][0]["parts"]):
        mesh,faces=part_faces(stage,part)
        if str(mesh.GetPath())!=source:continue
        # The two real fixtures author right-handed triangles with positive transforms.
        assert mesh.GetOrientationAttr().Get()==UsdGeom.Tokens.rightHanded
        ids=mesh.GetFaceVertexIndicesAttr().Get()
        order=[ids[f*3+j] for f in faces for j in range(3)]
        got=[row for index,row in actual if index==i]
        assert len(got)==len(order)
        for v,p in zip(order,got):
            if v in seen:
                j,q=seen[v]
                if j!=i:
                    shared.add(v)
                    delta=math.dist(p[:3],q[:3]);assert delta<1e-6,(v,i,j,delta)
                    worst=max(worst,delta)
            else:seen[v]=(i,p)
    assert shared,"fixture must include shared source vertices across material seams"
    return len(shared),worst

def corners(text):
    return [(int(s[1]),tuple(map(float,s[2:]))) for s in (line.split() for line in text.splitlines() if line.startswith("Corner "))]

def check(stage,meta,source,text,t,override=None):
    actual=corners(text);maximum=[0.,0.]
    for i,part in enumerate(meta["frames"][0]["parts"]):
        want=expected_part(stage,part,t,source,override)
        got=[row for index,row in actual if index==i]
        assert len(got)==len(want[0]),(part,len(got),len(want[0]))
        for k,stream in enumerate(want):
            e=max(math.dist(a[3*k:3*k+3],b) for a,b in zip(got,stream))
            assert e<5e-5,(part,t,override,k,e)
            maximum[k]=max(maximum[k],e)
    return maximum

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cook",type=Path,required=True)
    parser.add_argument("--player",type=Path,required=True)
    parser.add_argument("--cache",type=Path)
    parser.add_argument("--strict",action="store_true")
    parser.add_argument("--output",type=Path)
    a=parser.parse_args();cook=a.cook.resolve(strict=True);player=a.player.resolve(strict=True)
    results={}
    with tempfile.TemporaryDirectory(prefix="usd-partitioned-") as work:
        base=Path(work)
        for label,rig in (("PartitionedMorph",False),("PartitionedRig",True)):
            src=base/(label+".usda");source=build(src,rig);digest=sha(src);out=base/(label+"-bridge")
            args=[sys.executable,BRIDGE,src,"--output",out,"--native-skeleton","--all-samples"]
            if a.strict:args.append("--strict-isolation")
            run(args);meta=json.loads((out/"manifest.json").read_text())
            glb=out/meta["frames"][0]["file"];data=glb.read_bytes();n=struct.unpack_from("<I",data,12)[0];doc=json.loads(data[20:20+n])
            assert len(doc["meshes"])==2 and len(meta["frames"][0]["parts"])==4
            mi=next(i for i,m in enumerate(doc["meshes"]) if m["name"]==source)
            mesh=doc["meshes"][mi];assert len(mesh["primitives"])==3
            node=next(i for i,v in enumerate(doc["nodes"]) if v.get("mesh")==mi)
            assert len([v for v in doc["nodes"] if v.get("mesh")==mi])==1
            assert ("skin" in doc["nodes"][node])==rig
            names=[p["extras"]["blackUsdPartPath"] for p in mesh["primitives"]]
            assert names==[p for p in meta["frames"][0]["parts"] if p==source or p.startswith(source+"/")]
            assert len({p["material"] for p in mesh["primitives"]})==3
            assert len({tuple(doc["materials"][p["material"]]["pbrMetallicRoughness"]["baseColorFactor"]) for p in mesh["primitives"]})==3
            assert all(len(p["targets"])==3 for p in mesh["primitives"])
            drivers=mesh["extras"]["blackUsdMorphDrivers"];assert [x["name"] for x in drivers]==["squash","stretch","stretch"]
            weights=[v for v in doc["animations"][0]["channels"] if v["target"]["path"]=="weights"]
            assert len(weights)==2 and len([v for v in weights if v["target"]["node"]==node])==1
            cooked=base/(label+".bchar");run([cook,"cook",glb,cooked,"--hz","120"])
            assert struct.unpack_from("<I",cooked.read_bytes(),8)[0]==5
            stage=Usd.Stage.Open(str(src));tcps=meta["time_codes_per_second"];first=meta["animation_time_codes"][0]
            maximum=[0.,0.]
            # Authored keys, knot events, and fractional samples.
            clocks=sorted(set(meta["shape_event_time_codes"]+[i*1.25 for i in range(25)]))
            for t in clocks:
                v=check(stage,meta,source,run([cook,"inspect-pose",cooked,str((t-first)/tcps)]),t)
                maximum=[max(x,y) for x,y in zip(maximum,v)]
            t=12.5;before=run([cook,"inspect-pose",cooked,str((t-first)/tcps)])
            baseline=corners(before);edited_max=[0.,0.];changed_parts=set();seam_max=0.;seam_count=0
            for w in (-.3,0.,.2,.4,.75,1.,1.3):
                text=run([cook,"inspect-morph",cooked,str((t-first)/tcps),str(node),"1",str(w)])
                assert "Driver stretch" in text and "Linked parts 3" in text
                v=check(stage,meta,source,text,t,("stretch",w))
                edited_max=[max(x,y) for x,y in zip(edited_max,v)]
                count,delta=seam_check(stage,meta,source,text);seam_count=max(seam_count,count);seam_max=max(seam_max,delta)
                for (i,p),(j,q) in zip(baseline,corners(text)):
                    assert i==j
                    if p!=q:changed_parts.add(i)
            partition_indices={i for i,p in enumerate(meta["frames"][0]["parts"]) if p in names}
            assert changed_parts==partition_indices,(changed_parts,partition_indices)
            # Forged missing primitive morph lane: no partial cook.
            bad=json.loads(json.dumps(doc));bad["meshes"][mi]["primitives"][1]["targets"].pop()
            js=json.dumps(bad,separators=(",",":")).encode();js+=b" "*((-len(js))%4)
            content=struct.pack("<II",len(js),0x4e4f534a)+js+data[20+n:]
            bad_glb=base/(label+"-bad.glb");bad_glb.write_bytes(struct.pack("<III",0x46546c67,2,len(content)+12)+content)
            bad_cooked=base/(label+"-bad.bchar");run([cook,"cook",bad_glb,bad_cooked],expect=1);assert not bad_cooked.exists()
            # Source face partitions must still be rejected transactionally if they overlap.
            overlap=base/(label+"-overlap.usda");shutil.copy2(src,overlap);bad_stage=Usd.Stage.Open(str(overlap))
            red=UsdGeom.Subset(bad_stage.GetPrimAtPath(source+"/RedFaces"));blue=UsdGeom.Subset(bad_stage.GetPrimAtPath(source+"/BlueFaces"))
            blue.GetIndicesAttr().Set(Vt.IntArray(list(blue.GetIndicesAttr().Get())+[red.GetIndicesAttr().Get()[0]]))
            bad_stage.GetRootLayer().Save();bad_stage=None;bad_digest=sha(overlap);bad_out=base/(label+"-overlap-out")
            cmd=[sys.executable,BRIDGE,overlap,"--output",bad_out,"--native-skeleton","--all-samples"]
            if a.strict:cmd.append("--strict-isolation")
            run(cmd,expect=2);assert not bad_out.exists() and sha(overlap)==bad_digest
            baked=compare_baked_native(src,base/(label+"-baked"),cooked,cook,a.cache,
                lambda st,part,t:expected_part(st,part,t,source),a.strict,a.output,meta["shape_event_time_codes"])
            stage=None;assert sha(src)==digest
            # Verify same published artifact path and stable registry revision with a source reimport.
            project=base/(label+"-project");project.mkdir();shutil.copy2(src,project/src.name)
            registry=base/(label+"-registry");trust="--strict-isolation" if a.strict else "--trusted-local-project"
            def editor(*args):
                return json.loads(run([sys.executable,ROOT/"tools/scene_asset_editor.py","--store",registry,*args]))
            tools=["--cook",cook,"--player",player]
            r1=editor("import",label.lower(),"--project-root",project,"--source",src.name,*tools,trust,"--native-skeleton","--all-samples")
            st=Usd.Stage.Open(str(project/src.name))
            weights=UsdSkel.Animation(st.GetPrimAtPath("/IndependentMorph/Shapes")).GetBlendShapeWeightsAttr()
            weights.Set(Vt.FloatArray([.3,.25]),30);st.GetRootLayer().Save();st=None
            r2=editor("reimport",label.lower(),"--project-root",project,*tools,*(() if a.strict else (trust,)))
            assert r1["asset_id"]==r2["asset_id"] and r1["revision"]!=r2["revision"]
            editor("rollback",label.lower(),r1["revision"])
            resolved=editor("resolve",label.lower());assert resolved["cooked_sha256"]==r1["cooked_sha256"]
            (project/src.name).unlink();src.unlink();shutil.rmtree(out)
            assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in run([player,cooked,"--frames","31"])
            assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in run([player,resolved["path"],"--frames","31"])
            results[label]={"frames":len(clocks),"logical_edits":7,"partition_count":3,"seam_vertices":seam_count,"seam_max_m":seam_max,"baked_parity":baked,"changed_parts":sorted(changed_parts),"source_max":maximum,"edited_max":edited_max,"glb_sha256":meta["frames"][0]["sha256"],"cooked_sha256":sha(cooked),"source_sha256":digest}
            if a.output:a.output.mkdir(parents=True,exist_ok=True);shutil.copy2(cooked,a.output/cooked.name)
            print(label,results[label],flush=True)
    if a.output:(a.output/"results.json").write_text(json.dumps(results,indent=2)+"\n",encoding="utf-8")
    print("USD_PARTITIONED_MORPH PASS",flush=True)
if __name__=="__main__":main()
