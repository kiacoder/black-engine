"""Independent public USD rig LBS oracle and native geometry-cache playback."""
import argparse,hashlib,json,math,shutil,struct,subprocess,sys,tempfile,zlib
from pathlib import Path
from pxr import Sdf,Usd,UsdGeom,UsdSkel,Gf,Vt
ROOT=Path(__file__).resolve().parents[1]
FIX=ROOT/"tests/assets/interchange_usd_public"
BRIDGE=ROOT/"tools/usd_import_bridge.py"
COOK=ROOT/"tools/cook_geometry_cache.py"
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def run(args,expect=0):
    p=subprocess.run([str(x) for x in args],capture_output=True,text=True,timeout=180)
    assert p.returncode==expect,(args,p.returncode,p.stdout[-1000:],p.stderr[-1000:])
    return p.stdout+p.stderr
def normal_matrix(m):
    return Gf.Matrix3d(*[float(m[r][c]) for r in range(3) for c in range(3)]).GetInverse().GetTranspose()
def direction(v,m):return Gf.Vec3d(*[sum(float(v[r])*float(m[r][c]) for r in range(3)) for c in range(3)])
def axis(v,up):return (v[0],v[2],-v[1]) if up=="Z" else tuple(v)
def norm(v):
    k=math.sqrt(sum(x*x for x in v));return tuple(x/k for x in v)
def glb_arrays(p,part=None):
    data=p.read_bytes()
    magic,version,length=struct.unpack_from("<4sII",data)
    assert magic==b"glTF" and version==2 and length==len(data)
    j=struct.unpack_from("<I",data,12)[0];doc=json.loads(data[20:20+j]);blob=data[28+j:]
    meshes=doc["meshes"]
    if part is not None:meshes=[m for m in meshes if m["name"]==part]
    assert len(meshes)==1
    prim=meshes[0]["primitives"][0]
    def get(name):
        a=doc["accessors"][prim["attributes"][name]];v=doc["bufferViews"][a["bufferView"]]
        assert a["type"]=="VEC3" and a["componentType"]==5126
        return [struct.unpack_from("<fff",blob,v["byteOffset"]+i*12) for i in range(a["count"])]
    return get("POSITION"),get("NORMAL")
def reference(stage,t,part=None,native_normal=False,override=None):
    cache=UsdSkel.Cache()
    matches=[]
    for p in stage.Traverse():
        if p.IsA(UsdSkel.Root):
            assert cache.Populate(UsdSkel.Root(p),Usd.PrimDefaultPredicate)
            matches+=cache.ComputeSkelBindings(UsdSkel.Root(p),Usd.PrimDefaultPredicate)
    if part is not None:matches=[b for b in matches if any(str(q.GetPrim().GetPath())==part for q in b.GetSkinningTargets())]
    assert len(matches)==1
    b=matches[0];skel=b.GetSkeleton();sq=cache.GetSkelQuery(skel)
    target=next(q for q in b.GetSkinningTargets() if part is None or str(q.GetPrim().GetPath())==part)
    q=cache.GetSkinningQuery(target.GetPrim());m=UsdGeom.Mesh(q.GetPrim())
    time=Usd.TimeCode(t);pts=m.GetPointsAttr().Get(time)
    pv=UsdGeom.PrimvarsAPI(q.GetPrim()).GetPrimvar("normals")
    is_pv=pv and pv.GetAttr().HasAuthoredValueOpinion()
    source_norm=pv.ComputeFlattened(time) if is_pv else m.GetNormalsAttr().Get(time)
    fv=str(pv.GetInterpolation() if is_pv else m.GetNormalsInterpolation())=="faceVarying"
    indices=list(m.GetFaceVertexIndicesAttr().Get(time))
    normal_points=indices if fv else list(range(len(pts)))
    # Independent authored blend shape accumulation before LBS. Check the
    # shape order against the animation names rather than assuming index order.
    api=UsdSkel.BindingAPI(q.GetPrim())
    names=list(api.GetBlendShapesAttr().Get() or [])
    if names:
        anim=UsdSkel.Animation(UsdSkel.BindingAPI(skel.GetPrim()).GetInheritedAnimationSource())
        animated=list(anim.GetBlendShapesAttr().Get())
        ws=anim.GetBlendShapeWeightsAttr().Get(time)
        pts=[Gf.Vec3d(p) for p in pts];source_norm=[Gf.Vec3d(n) for n in source_norm]
        for name,path in zip(names,api.GetBlendShapeTargetsRel().GetTargets()):
            shape=UsdSkel.BlendShape(stage.GetPrimAtPath(path))
            indices=shape.GetPointIndicesAttr().Get() or range(len(pts))
            weight=float(override[1] if override and name==override[0] else ws[animated.index(name)])
            # Independent piecewise interpolation over authored shapes, not
            # the bridge's SDK coefficient extraction or its emitted keys.
            entries=[(0.,[],[]),(1.,shape.GetOffsetsAttr().Get(),shape.GetNormalOffsetsAttr().Get() or [])]
            entries.extend((float(ib.GetWeight()),ib.GetOffsets(),ib.GetNormalOffsets() or []) for ib in shape.GetAuthoredInbetweens())
            entries.sort(key=lambda e:e[0])
            k=next((k for k in range(len(entries)-1) if weight<=entries[k+1][0]),len(entries)-2)
            lo,hi=entries[k:k+2];u=(weight-lo[0])/(hi[0]-lo[0])
            for row,coefficient in ((lo,1-u),(hi,u)):
                for i,d in zip(indices,row[1]):pts[i]+=Gf.Vec3d(d)*coefficient
                if fv:
                    deltas=dict(zip(indices,row[2]))
                    for c,i in enumerate(normal_points):
                        if i in deltas:source_norm[c]+=Gf.Vec3d(deltas[i])*coefficient
                else:
                    for i,d in zip(indices,row[2]):source_norm[i]+=Gf.Vec3d(d)*coefficient
    ids,weights=q.ComputeVaryingJointInfluences(len(pts),time);width=q.GetNumInfluencesPerComponent()
    # Independent row-vector LBS: local joint-to-skeleton pose and inverse authored bind,
    # then weighted transform of bind-space point. Do not call bridge's SkinPoints/Normals.
    bind=skel.GetBindTransformsAttr().Get();posed=sq.ComputeJointSkelTransforms(time)
    full_xforms=[a.GetInverse()*v for a,v in zip(bind,posed)]
    # Independently walk the composed prim ancestry for an explicit palette.
    owner=q.GetPrim();local=[]
    while owner and not owner.IsPseudoRoot():
        attr=owner.GetAttribute("skel:joints")
        if attr and attr.IsAuthored():
            local=list(attr.Get());break
        owner=owner.GetParent()
    if local:assert list(q.GetJointOrder())==local
    full=list(sq.GetJointOrder())
    xforms=[full_xforms[full.index(j)] for j in local] if local else full_xforms
    gb=q.GetGeomBindTransform(time)
    xf=UsdGeom.XformCache(time).GetLocalToWorldTransform(skel.GetPrim())
    up=str(UsdGeom.GetStageUpAxis(stage));meters=UsdGeom.GetStageMetersPerUnit(stage)
    bn=normal_matrix(gb);jn=[normal_matrix(x) for x in xforms];wn=normal_matrix(xf)
    pos=[];normals=[]
    for i,p in enumerate(pts):
        a=gb.Transform(Gf.Vec3d(p));sp=Gf.Vec3d(0)
        for k in range(i*width,(i+1)*width):
            sp+=xforms[ids[k]].Transform(a)*float(weights[k])
        pos.append(tuple(v*meters for v in axis(xf.Transform(sp),up)))
    for i,n in zip(normal_points,source_norm):
        b=direction(n,bn);sn=Gf.Vec3d(0)
        for k in range(i*width,(i+1)*width):
            sn+=direction(b,jn[ids[k]])*float(weights[k])
        if native_normal:
            # Black Engine uses inverse transpose of the blended affine,
            # rather than USD's weighted per-joint inverse transposes.
            blended=Gf.Matrix4d(*[sum(float(weights[k])*float(xforms[ids[k]][r][c]) for k in range(i*width,(i+1)*width)) for r in range(4) for c in range(4)])
            sn=direction(b,normal_matrix(blended))
        normals.append(norm(axis(direction(sn,wn),up)))
    if not native_normal:
        # Validate the independent calculation against the actual USD SDK as
        # well, including the shape-adjusted bind points and normal offsets.
        sdk_points=Vt.Vec3fArray([Gf.Vec3f(p) for p in pts])
        sdk_normals=Vt.Vec3fArray([Gf.Vec3f(n) for n in source_norm])
        assert q.ComputeSkinnedPoints(Vt.Matrix4dArray(full_xforms),sdk_points,time)
        normal_ids=Vt.IntArray([ids[i*width+k] for i in normal_points for k in range(width)]) if fv else ids
        normal_weights=Vt.FloatArray([weights[i*width+k] for i in normal_points for k in range(width)]) if fv else weights
        assert UsdSkel.SkinNormals("classicLinear",bn,Vt.Matrix3dArray(jn),normal_ids,normal_weights,width,sdk_normals,True)
        sdk_positions=[tuple(v*meters for v in axis(xf.Transform(Gf.Vec3d(p)),up)) for p in sdk_points]
        sdk_directions=[norm(axis(direction(n,wn),up)) for n in sdk_normals]
        assert max(math.dist(a,b) for a,b in zip(pos,sdk_positions))<5e-5
        assert max(math.dist(a,b) for a,b in zip(normals,sdk_directions))<5e-5
    indices=list(m.GetFaceVertexIndicesAttr().Get(time));assert all(c==3 for c in m.GetFaceVertexCountsAttr().Get(time))
    order=list(range(len(indices)))
    flip=(m.GetOrientationAttr().Get(time)=="leftHanded") != (xf.GetDeterminant()<0)
    if flip:
        for i in range(0,len(order),3):order[i+1],order[i+2]=order[i+2],order[i+1]
    return [pos[indices[i]] for i in order],[normals[i if fv else indices[i]] for i in order]
def compare_frames(src,output):
    stage=Usd.Stage.Open(str(src));assert stage
    meta=json.loads((output/"manifest.json").read_text());assert meta["deformation"]=="usdskel-lbs-baked"
    maximum=[0.,0.]
    for f in meta["frames"]:
        expected=reference(stage,f["time_code"]);actual=glb_arrays(output/f["file"])
        for i,(a,b) in enumerate(zip(actual,expected)):
            assert len(a)==len(b)
            error=max(math.dist(x,y) for x,y in zip(a,b))
            maximum[i]=max(maximum[i],error)
    assert maximum[0]<5e-5 and maximum[1]<5e-5,maximum
    return meta,maximum
def compare_native(src,meta,path):
    source=Usd.Stage.Open(str(src));assert source
    data=path.read_bytes()
    magic,version,length,crc=struct.unpack_from("<8sIQI",data)
    assert magic==b"BLACKGEO" and version==1 and length==len(data)-24 and zlib.crc32(data[24:])==crc
    origin,count=struct.unpack_from("<II",data,24)
    assert origin==1 and count==len(meta["frames"])
    offset=32;maximum=[0.,0.]
    for f in meta["frames"]:
        seconds,size=struct.unpack_from("<dQ",data,offset);offset+=16
        end=offset+size;assert end<=len(data) and abs(seconds-f["seconds"])<1e-10
        def u():
            nonlocal offset
            assert offset+4<=end
            x=struct.unpack_from("<I",data,offset)[0];offset+=4;return x
        def stream(fmt):
            nonlocal offset
            n=u();stride=struct.calcsize("<"+fmt)
            assert n<=1000000 and offset+n*stride<=end
            values=[struct.unpack_from("<"+fmt,data,offset+i*stride) for i in range(n)]
            offset+=n*stride;return values
        assert u()==1
        label=u();assert offset+label<=end;offset+=label
        pos=stream("ffffff");indices=stream("I");normals=stream("fff")
        assert len(pos)==len(normals) and all(0<=i[0]<len(pos) for i in indices)
        actual=([pos[i[0]][:3] for i in indices],[normals[i[0]] for i in indices])
        expected=reference(source,f["time_code"])
        for k,(a,b) in enumerate(zip(actual,expected)):
            assert len(a)==len(b)
            maximum[k]=max(maximum[k],max(math.dist(x,y) for x,y in zip(a,b)))
        offset=end
    assert offset==len(data) and max(maximum)<5e-5,maximum
    return maximum
def compare_baked_native(src,out,cooked,cook,cache,oracle,strict=False,output=None,native_events=None,verify_cache_parts=False):
    """Compare every exported sample against independent source and native playback."""
    cmd=[sys.executable,BRIDGE,src,"--output",out,"--bake-skeleton","--all-samples","--bake-step","2.5"]
    if strict:cmd.append("--strict-isolation")
    run(cmd)
    stage=Usd.Stage.Open(str(src));assert stage
    meta=json.loads((out/"manifest.json").read_text())
    assert meta["deformation"]=="usdskel-lbs-baked"
    if native_events is not None:
        assert set(native_events)<={f["time_code"] for f in meta["frames"]},"bake grid lost an authored morph event"
    first=meta["frames"][0]["time_code"];tcps=meta["time_codes_per_second"]
    maximum=[0.,0.];parity=[0.,0.]
    for f in meta["frames"]:
        t=f["time_code"]
        text=run([cook,"inspect-pose",cooked,format((t-first)/tcps,".17g")])
        corners=[line.split() for line in text.splitlines() if line.startswith("Corner ")]
        for idx,part in enumerate(f["parts"]):
            baked=glb_arrays(out/f["file"],part)
            expected=oracle(stage,part,t)
            native=[tuple(map(float,line[2:])) for line in corners if int(line[1])==idx]
            assert len(native)==len(baked[0])==len(expected[0]),(part,t)
            for k,(b,e) in enumerate(zip(baked,expected)):
                err=max(math.dist(x,y) for x,y in zip(b,e))
                diff=max(math.dist(x[3*k:3*k+3],y) for x,y in zip(native,b))
                assert max(err,diff)<5e-5,(src.name,part,t,k,err,diff)
                maximum[k]=max(maximum[k],err);parity[k]=max(parity[k],diff)
    # Exact selected-time route independently retains the source time.
    explicit=out.parent/(out.name+"-single")
    cmd=[sys.executable,BRIDGE,src,"--output",explicit,"--bake-skeleton","--time","12.5"]
    if strict:cmd.append("--strict-isolation")
    run(cmd);single=json.loads((explicit/"manifest.json").read_text())
    assert len(single["frames"])==1 and single["frames"][0]["time_code"]==12.5
    for part in single["frames"][0]["parts"]:
        for b,e in zip(glb_arrays(explicit/single["frames"][0]["file"],part),oracle(stage,part,12.5)):
            assert max(math.dist(x,y) for x,y in zip(b,e))<5e-5
    result={"frames":len(meta["frames"]),"source_max":maximum,"native_max":parity}
    if cache:
        package=out.parent/(src.stem+".bgcache")
        run([sys.executable,COOK,out/"manifest.json","--cache-exe",cache,"--output",package])
        if verify_cache_parts:
            from geometry_cache_numeric_oracle import cache_glb_parity
            result["cache_glb_parity"]=cache_glb_parity(package,meta,out,glb_arrays)
        if len(meta["frames"][0]["parts"])==1 and UsdSkel.BindingAPI(stage.GetPrimAtPath(meta["frames"][0]["parts"][0])).GetSkeletonRel().IsAuthored():
            result["cache_source_max"]=compare_native(src,meta,package)
        stage=None
        shutil.rmtree(out);shutil.rmtree(explicit)
        # Isolate the package: no source files or intermediate assets in its working directory.
        with tempfile.TemporaryDirectory(prefix="usd-baked-playback-") as clean:
            isolated=Path(clean)/package.name;shutil.copy2(package,isolated)
            playback=run([cache,"play",isolated])
            assert "PASS" in playback,playback
        result["cache_sha256"]=sha(package)
        if output:
            output.mkdir(parents=True,exist_ok=True);shutil.copy2(package,output/package.name)
    print("BAKED_NATIVE_PARITY",src.name,result,flush=True)
    return result

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache",type=Path,required=True)
    parser.add_argument("--output",type=Path)
    parser.add_argument("--strict",action="store_true",help="require positive strict Linux source import")
    a=parser.parse_args();exe=a.cache.resolve(strict=True)
    results={}
    with tempfile.TemporaryDirectory(prefix="usd-skeletal-qualification-") as tmp:
        base=Path(tmp);source=base/"source";source.mkdir();cooked=base/"cooked";cooked.mkdir()
        for name,count in (("RiggedSimple",50),("RiggedFigure",2),("RiggedFigure-resampled",31)):
            src=source/(name+".usdz");original=FIX/("RiggedFigure.usdz" if name.endswith("-resampled") else src.name);shutil.copy2(original,src);digest=sha(src)
            output=base/(name+"-snapshots")
            cmd=[sys.executable,BRIDGE,src,"--output",output,"--bake-skeleton","--all-samples"]
            if name.endswith("-resampled"):cmd.extend(["--bake-step","1"])
            if a.strict:cmd.append("--strict-isolation")
            run(cmd);meta,err=compare_frames(src,output);assert len(meta["frames"])==count
            if name.endswith("-resampled"):assert meta["bake_step_time_codes"]==1 and [f["time_code"] for f in meta["frames"]]==list(range(31))
            # Explicit subframe tests validate interpolated USD animation, not interpolated cache.
            mid=base/(name+"-mid");t=25.5 if name=="RiggedSimple" else 15.
            cmd=[sys.executable,BRIDGE,src,"--output",mid,"--bake-skeleton","--time",str(t)]
            if a.strict:cmd.append("--strict-isolation")
            run(cmd);_,mid_err=compare_frames(src,mid)
            cache=cooked/(name+".bgcache")
            run([sys.executable,COOK,output/"manifest.json","--cache-exe",exe,"--output",cache])
            native_err=compare_native(src,meta,cache)
            assert sha(src)==digest
            src.unlink();shutil.rmtree(output);shutil.rmtree(mid)
            text=run([exe,"stream-play",cache]);assert "SELF_CONTAINED_GEOMETRY_CACHE_PLAYBACK PASS" in text
            import re
            hashes=re.findall(r"Geometry position hash: (\d+)",text)
            assert len(hashes)==count and len(set(hashes))>1,(count,hashes)
            results[name]={"source_sha256":digest,"samples":count,"max_position_error_m":err[0],"max_normal_error":err[1],
                           "mid_time":t,"mid_position_error_m":mid_err[0],"mid_normal_error":mid_err[1],
                           "cache_sha256":sha(cache),"cache_bytes":cache.stat().st_size,"distinct_positions":len(set(hashes)),
                           "native_max_position_error_m":native_err[0],"native_max_normal_error":native_err[1]}
            if a.output:
                a.output.mkdir(parents=True,exist_ok=True)
                dest=a.output/cache.name
                assert not dest.exists();shutil.copy2(cache,dest)
            print("PASS",name,json.dumps(results[name]),flush=True)
        # Real upstream stage converted to temporary ASCII layer, then one
        # deliberately invalid authored property at a time; always no publication.
        original=FIX/"RiggedSimple.usdz"
        for label in ("index","weight","method","missing_binding","blend_shape"):
            src=source/(label+".usda")
            stage=Usd.Stage.Open(str(original))
            assert stage.GetRootLayer().Export(str(src))
            edit=Usd.Stage.Open(str(src));mesh=next(p for p in edit.Traverse() if p.IsA(UsdGeom.Mesh))
            if label=="index":
                a1=mesh.GetAttribute("primvars:skel:jointIndices");v=a1.Get();v[0]=9999;a1.Set(v)
            elif label=="weight":
                a1=mesh.GetAttribute("primvars:skel:jointWeights");v=a1.Get();v[0]=10.;a1.Set(v)
            elif label=="method":
                mesh.CreateAttribute("primvars:skel:skinningMethod",Sdf.ValueTypeNames.Token).Set("unsupportedSkinningMethod")
            elif label=="missing_binding":
                mesh.GetRelationship("skel:skeleton").ClearTargets(True)
            else:
                mesh.CreateAttribute("skel:blendShapes",Sdf.ValueTypeNames.TokenArray).Set(["unsupported"])
            edit.GetRootLayer().Save();digest=sha(src)
            out=base/("bad-"+label)
            cmd=[sys.executable,BRIDGE,src,"--output",out,"--bake-skeleton","--all-samples"]
            if a.strict:cmd.append("--strict-isolation")
            result=run(cmd,expect=2)
            assert not out.exists() and sha(src)==digest
            print("PASS malformed",label,result.splitlines()[-1],flush=True)
        # Two independent roots in one confined local composition.
        # Strict single-file mode intentionally refuses loose sublayers; run
        # this composed fixture on the bounded-worker lane only.
        if not a.strict:
            combo=source/"combined.usda"
            for name in ("RiggedSimple","RiggedFigure"):
                st=Usd.Stage.Open(str(FIX/(name+".usdz")))
                assert st.GetRootLayer().Export(str(source/(name+".usda")))
            combined=Sdf.Layer.CreateNew(str(combo));combined.subLayerPaths=["RiggedSimple.usda","RiggedFigure.usda"]
            cs=Usd.Stage.Open(combined);cs.SetStartTimeCode(0);cs.SetEndTimeCode(50);cs.SetTimeCodesPerSecond(24)
            UsdGeom.SetStageUpAxis(cs,UsdGeom.Tokens.y);UsdGeom.SetStageMetersPerUnit(cs,1.0);combined.Save()
            dest=base/"combined-output"
            run([sys.executable,BRIDGE,combo,"--output",dest,"--bake-skeleton","--all-samples"])
            manifest=json.loads((dest/"manifest.json").read_text())
            assert len(manifest["frames"])==51
            for f in manifest["frames"]:
                assert len(f["parts"])==2 and f["parts"][0]!=f["parts"][1]
                for part in f["parts"]:
                    expected=reference(cs,f["time_code"],part);actual=glb_arrays(dest/f["file"],part)
                    assert all(len(x)==len(y) and max(math.dist(v,w) for v,w in zip(x,y))<5e-5 for x,y in zip(actual,expected))
            combined_cache=cooked/"combined.bgcache"
            run([sys.executable,COOK,dest/"manifest.json","--cache-exe",exe,"--output",combined_cache])
            for q in (combo,source/"RiggedSimple.usda",source/"RiggedFigure.usda"):q.unlink()
            assert "SELF_CONTAINED_GEOMETRY_CACHE_PLAYBACK PASS" in run([exe,"stream-play",combined_cache])
            print("PASS independent two-root composed skeletal scene 51 frames; source-free playback")
        # Explicit resampling over-budget and previous default refusal.
        src=source/"budget.usdz";shutil.copy2(FIX/"RiggedFigure.usdz",src)
        bad=base/"budget-refused"
        cmd=[sys.executable,BRIDGE,src,"--output",bad,"--bake-skeleton","--all-samples","--bake-step","0.01"]
        if a.strict:cmd.append("--strict-isolation")
        assert "resampling exceeds frame budget" in run(cmd,expect=2) and not bad.exists()
        default=base/"default-refused"
        assert "unsupported relationship" in run([sys.executable,BRIDGE,src,"--output",default,"--all-samples"],expect=2) and not default.exists()
        # Real transactional editor recipe retained; no implicit downgrade.
        registry=base/"registry"
        def editor(*x):
            p=subprocess.run([sys.executable,str(ROOT/"tools/scene_asset_editor.py"),"--store",str(registry),*map(str,x)],capture_output=True,text=True,timeout=240)
            assert p.returncode==0,(p.returncode,p.stdout,p.stderr)
            return json.loads(p.stdout)
        trust="--strict-isolation" if a.strict else "--trusted-local-project"
        r1=editor("import","rig","--project-root",source,"--source","budget.usdz","--cache",exe,trust,"--bake-skeleton","--all-samples","--bake-step","1")
        h=editor("history","rig")
        assert h["recipe"]["bake_skeleton"] and h["recipe"]["bake_step"]==1 and h["revisions"][0]["receipt"]["deformation"]=="usdskel-lbs-baked"
        shutil.copy2(FIX/"RiggedSimple.usdz",src)
        r2=editor("reimport","rig","--project-root",source,"--cache",exe,"--trusted-local-project")
        assert r1["asset_id"]==r2["asset_id"] and r1["revision"]!=r2["revision"]
        history=editor("history","rig")
        assert history["recipe"]==h["recipe"]
        editor("rollback","rig",r1["revision"]);old=editor("resolve","rig")
        src.unlink()
        run([exe,"stream-play",old["path"]])
        print("PASS stable editor skeletal recipe, reimport and source-free rollback")
        if a.output:(a.output/"receipt.json").write_text(json.dumps(results,indent=2,sort_keys=True)+"\n",encoding="utf-8")
    print("PASS USD skeletal authored samples, interpolated snapshots, source-free native cache, 5 refusal tests")
if __name__=="__main__":main()
