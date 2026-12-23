"""Independent SDK transform-stack and native matrix/corner parity."""
import argparse,json,math,shutil,struct,sys,tempfile
from pathlib import Path
from pxr import Gf,Usd,UsdGeom,UsdSkel
from usd_skeletal_bake_tests import ROOT,BRIDGE,run,sha,compare_baked_native
from usd_mixed_native_tests import build_morph,cube,oracle

def animated(op,a,b,mid=None):
    op.Set(a,0);op.Set(b,30)
    if mid is not None:op.Set(mid,11)
    return op

def pivot_stack(x):
    x.ClearXformOpOrder()
    animated(x.AddTranslateOp(opSuffix="travel"),Gf.Vec3d(0.,0.,0.),Gf.Vec3d(.35,.25,-.2))
    animated(x.AddTranslateOp(opSuffix="pivot"),Gf.Vec3d(.2,.3,.1),Gf.Vec3d(.45,.2,-.12))
    animated(x.AddRotateXYZOp(opSuffix="turn"),Gf.Vec3f(0,0,0),Gf.Vec3f(35,425,-50),Gf.Vec3f(10,110,15))
    animated(x.AddScaleOp(opSuffix="shape"),Gf.Vec3f(1,.75,1.1),Gf.Vec3f(.7,1.25,1.3))
    x.AddTranslateOp(opSuffix="pivot",isInverseOp=True)

def setup(path,gallery=False):
    stage=Usd.Stage.CreateNew(str(path))
    morph=build_morph(stage,False)
    root=UsdGeom.Xformable(stage.GetPrimAtPath("/MorphRoot"))
    animated(root.AddTranslateOp(opSuffix="rootTravel"),Gf.Vec3d(0.,0.,0.),Gf.Vec3d(.15,.1,.25))
    carrier=UsdGeom.Xformable(morph.GetPrim().GetParent())
    pivot_stack(carrier)
    # Both inherited and detached children of an animated parent.
    sibling=cube(stage,"/MorphRoot/Carrier/Attached")
    sibling.AddTranslateOp().Set(Gf.Vec3d(-1.5,0,.2))
    sibling.AddScaleOp().Set(Gf.Vec3f(.4,.4,.4))
    reset=UsdGeom.Xform.Define(stage,"/MorphRoot/Carrier/Detached")
    reset.SetResetXformStack(True)
    shift=reset.AddTranslateOp();shift.Set(Gf.Vec3d(1.7,0.,0.))
    animated(reset.AddRotateYOp(),-20.,390.)
    prop=cube(stage,"/MorphRoot/Carrier/Detached/Prop")
    prop.AddScaleOp().Set(Gf.Vec3f(.45,.45,.45))
    if gallery:
        parent=UsdGeom.Xform.Define(stage,"/Gallery")
        parent.AddTranslateOp().Set(Gf.Vec3d(0,-2.5,0))
        for idx,order in enumerate(("XYZ","XZY","YXZ","YZX","ZXY","ZYX")):
            x=UsdGeom.Xform.Define(stage,"/Gallery/"+order)
            x.AddTranslateOp().Set(Gf.Vec3d(idx*1.6-4.,0,0))
            animated(getattr(x,"AddRotate"+order+"Op")(opSuffix="compound"),Gf.Vec3f(-30,20,5),
                     Gf.Vec3f(340,-450,720),Gf.Vec3f(140,-90,240))
            x.AddScaleOp().Set(Gf.Vec3f(.5,.8,.6))
            cube(stage,str(x.GetPath())+"/Object")
        x=UsdGeom.Xform.Define(stage,"/Gallery/Inverse")
        x.AddTranslateOp().Set(Gf.Vec3d(-4.,-1.6,0))
        animated(x.AddRotateZXYOp(opSuffix="pair"),Gf.Vec3f(10,15,-20),Gf.Vec3f(240,-295,365))
        x.AddScaleOp().Set(Gf.Vec3f(.7,1.2,.9))
        x.AddRotateZXYOp(opSuffix="pair",isInverseOp=True)
        animated(x.AddTranslateXOp(opSuffix="slide"),0.,.45)
        animated(x.AddScaleYOp(opSuffix="stretch"),.75,1.2)
        cube(stage,str(x.GetPath())+"/Object")
        x=UsdGeom.Xform.Define(stage,"/Gallery/StaticShear")
        x.AddTranslateOp().Set(Gf.Vec3d(-2.2,-1.6,.2))
        orient=x.AddOrientOp(opSuffix="pair")
        animated(orient,Gf.Quatf(1.),Gf.Quatf(math.cos(.7),Gf.Vec3f(0,math.sin(.7),0)))
        x.AddTransformOp().Set(Gf.Matrix4d(1,.2,0,0, 0,1,.15,0, 0,0,1,0, 0,0,0,1))
        x.AddOrientOp(opSuffix="pair",isInverseOp=True)
        x.AddScaleOp(opSuffix="constant").Set(Gf.Vec3f(1.25,.75,.9))
        x.AddScaleOp(opSuffix="constant",isInverseOp=True)
        animated(x.AddRotateXOp(opSuffix="multipleTurns"),0.,-720.)
        cube(stage,str(x.GetPath())+"/Object")
        # Reset a static ancestor within an animated subtree, then animate its child.
        detached=UsdGeom.Xform.Define(stage,"/Gallery/XYZ/StaticReset")
        detached.SetResetXformStack(True)
        detached.AddTranslateOp().Set(Gf.Vec3d(.5,2.0,0))
        child=UsdGeom.Xform.Define(stage,str(detached.GetPath())+"/Child")
        animated(child.AddRotateZOp(),0.,270.)
        cube(stage,str(child.GetPath())+"/Object")
    stage.SetStartTimeCode(0);stage.SetEndTimeCode(30);stage.SetTimeCodesPerSecond(24)
    UsdGeom.SetStageUpAxis(stage,UsdGeom.Tokens.z if gallery else UsdGeom.Tokens.y)
    UsdGeom.SetStageMetersPerUnit(stage,.01 if gallery else 1.)
    stage.GetRootLayer().Save()

def source_matrix(stage,prim,t):
    up=UsdGeom.GetStageUpAxis(stage);meters=UsdGeom.GetStageMetersPerUnit(stage)
    if up==UsdGeom.Tokens.z:
        basis=Gf.Matrix4d(meters,0,0,0,0,0,-meters,0,0,meters,0,0,0,0,0,1)
    else:basis=Gf.Matrix4d(meters,0,0,0,0,meters,0,0,0,0,meters,0,0,0,0,1)
    m=UsdGeom.XformCache(Usd.TimeCode(t)).GetLocalToWorldTransform(prim)
    return basis.GetInverse()*m*basis

def matrices(text):
    return {int(a[1]):list(map(float,a[2:])) for a in (line.split() for line in text.splitlines() if line.startswith("WorldMatrix "))}

def corner_check(stage,parts,text,t,override=None):
    rows=[line.split() for line in text.splitlines() if line.startswith("Corner ")]
    maximum=[0.,0.]
    for i,name in enumerate(parts):
        expected=oracle(stage,name,t,override if name=="/MorphRoot/Carrier/Face" else None)
        actual=[tuple(map(float,x[2:])) for x in rows if int(x[1])==i]
        assert len(actual)==len(expected[0]),(name,t,len(actual),len(expected[0]))
        for k,r in enumerate(expected):
            error=max(math.dist(a[3*k:3*k+3],b) for a,b in zip(actual,r))
            assert error<5e-5,(name,t,k,error)
            maximum[k]=max(maximum[k],error)
    return maximum

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cook",type=Path,required=True);parser.add_argument("--player",type=Path,required=True)
    parser.add_argument("--cache",type=Path);parser.add_argument("--strict",action="store_true");parser.add_argument("--output",type=Path)
    a=parser.parse_args();cook=a.cook.resolve(strict=True);player=a.player.resolve(strict=True)
    results={}
    with tempfile.TemporaryDirectory(prefix="usd-operation-stack-") as work:
        base=Path(work)
        for label,gallery in (("PivotMorph",False),("TransformGalleryZcm",True)):
            src=base/(label+".usda");setup(src,gallery);digest=sha(src);out=base/(label+"-bridge")
            cmd=[sys.executable,BRIDGE,src,"--output",out,"--native-skeleton","--all-samples"]
            if a.strict:cmd.append("--strict-isolation")
            run(cmd);meta=json.loads((out/"manifest.json").read_text())
            glb=out/meta["frames"][0]["file"];data=glb.read_bytes();n=struct.unpack_from("<I",data,12)[0];doc=json.loads(data[20:20+n])
            assert len(doc.get("skins",[]))==0
            assert any("#xform-op-" in v.get("name","") for v in doc["nodes"])
            assert any(c["target"]["path"]=="rotation" and doc["accessors"][doc["animations"][0]["samplers"][c["sampler"]]["input"]]["count"]>3 for c in doc["animations"][0]["channels"])
            reset=next(i for i,v in enumerate(doc["nodes"]) if v.get("name")=="/MorphRoot/Carrier/Detached")
            parents={child:i for i,v in enumerate(doc["nodes"]) for child in v.get("children",[])}
            root_node=reset
            while root_node in parents:root_node=parents[root_node]
            assert root_node in doc["scenes"][0]["nodes"] and doc["nodes"][root_node]["name"].startswith("/MorphRoot/Carrier/Detached#xform-op-")
            cooked=base/(label+".bchar");run([cook,"cook",glb,cooked,"--hz","120"])
            assert struct.unpack_from("<I",cooked.read_bytes(),8)[0]==5
            stage=Usd.Stage.Open(str(src));tcps=meta["time_codes_per_second"];first=meta["animation_time_codes"][0]
            paths={}
            for i,v in enumerate(doc["nodes"]):
                name=v.get("name","");prim=stage.GetPrimAtPath(name) if name.startswith("/") and "#" not in name else None
                if prim and UsdGeom.Xformable(prim) and "mesh" not in v:paths[i]=prim
            assert len(paths)>=4
            maximum=[0.,0.];matrix_error=0.;matrix_checks=0
            times=sorted(set(meta["shape_event_time_codes"]+[i*.625 for i in range(49)]))
            for t in times:
                seconds=(t-first)/tcps
                got=matrices(run([cook,"inspect-node-pose",cooked,str(seconds)]))
                for i,prim in paths.items():
                    want=source_matrix(stage,prim,t);v=got[i]
                    err=max(abs(v[4*r+c]-want[r][c]) for r in range(4) for c in range(4))
                    assert err<5e-5,(label,prim.GetPath(),t,err)
                    matrix_error=max(matrix_error,err);matrix_checks+=1
                e=corner_check(stage,meta["frames"][0]["parts"],run([cook,"inspect-pose",cooked,str(seconds)]),t)
                maximum=[max(x,y) for x,y in zip(maximum,e)]
            target=next(i for i,v in enumerate(doc["nodes"]) if v.get("name")=="/MorphRoot/Carrier/Face" and "mesh" in v)
            edit_max=[0.,0.]
            for w in (-.3,0.,.2,.4,.75,1.,1.3):
                t=12.5;out_text=run([cook,"inspect-morph",cooked,str((t-first)/tcps),str(target),"1",str(w)])
                e=corner_check(stage,meta["frames"][0]["parts"],out_text,t,("stretch",w))
                edit_max=[max(x,y) for x,y in zip(edit_max,e)]
            baked=compare_baked_native(src,base/(label+"-baked"),cooked,cook,a.cache,oracle,a.strict,a.output,meta["shape_event_time_codes"])
            stage=None;assert sha(src)==digest
            # Explicit refusal: inverse animated scale cannot use linear TRS.
            for bad_type in ("inverseScale","animatedMatrix","excessiveEuler","overBudgetEuler","halfRotation"):
                bad=base/(label+"-"+bad_type+".usda");shutil.copy2(src,bad);st=Usd.Stage.Open(str(bad))
                x=UsdGeom.Xformable(st.GetPrimAtPath("/MorphRoot/Carrier"))
                if bad_type=="inverseScale":x.AddScaleOp(opSuffix="shape",isInverseOp=True)
                elif bad_type=="animatedMatrix":animated(x.AddTransformOp(opSuffix="bad"),Gf.Matrix4d(1.),Gf.Matrix4d().SetTranslate(Gf.Vec3d(1,0,0)))
                elif bad_type=="excessiveEuler":animated(x.AddRotateZOp(opSuffix="bad"),0.,100000.)
                elif bad_type=="overBudgetEuler":animated(x.AddRotateZOp(opSuffix="bad"),0.,25000.)
                else:animated(x.AddRotateXOp(precision=UsdGeom.XformOp.PrecisionHalf,opSuffix="bad"),0.,20.)
                st.GetRootLayer().Save();st=None;bad_digest=sha(bad);dest=base/(bad.stem+"-out")
                cmd=[sys.executable,BRIDGE,bad,"--output",dest,"--native-skeleton","--all-samples"]
                if a.strict:cmd.append("--strict-isolation")
                message=run(cmd,expect=2)
                expected={"inverseScale":"animated inverse scale","animatedMatrix":"animated matrix","excessiveEuler":"angle outside budget","overBudgetEuler":"rotation subdivision budget","halfRotation":"half-precision"}
                assert expected[bad_type] in message,(bad_type,message)
                assert not dest.exists() and sha(bad)==bad_digest
            project=base/(label+"-project");project.mkdir();shutil.copy2(src,project/src.name)
            registry=base/(label+"-registry");trust="--strict-isolation" if a.strict else "--trusted-local-project"
            def editor(*args):
                return json.loads(run([sys.executable,ROOT/"tools/scene_asset_editor.py","--store",registry,*args]))
            tools=["--cook",cook,"--player",player]
            r1=editor("import",label.lower(),"--project-root",project,"--source",src.name,*tools,trust,"--native-skeleton","--all-samples")
            st=Usd.Stage.Open(str(project/src.name))
            st.GetPrimAtPath("/MorphRoot/Carrier").GetAttribute("xformOp:translate:travel").Set(Gf.Vec3d(.7,.3,.2),30)
            st.GetRootLayer().Save();st=None
            r2=editor("reimport",label.lower(),"--project-root",project,*tools,*(() if a.strict else (trust,)))
            assert r1["asset_id"]==r2["asset_id"] and r1["revision"]!=r2["revision"] and r1["cooked_sha256"]!=r2["cooked_sha256"]
            editor("rollback",label.lower(),r1["revision"])
            resolved=editor("resolve",label.lower());assert resolved["cooked_sha256"]==r1["cooked_sha256"]
            (project/src.name).unlink();src.unlink();shutil.rmtree(out)
            assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in run([player,resolved["path"],"--frames","31"])
            assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in run([player,cooked,"--frames","31"])
            results[label]={"times":len(times),"matrix_checks":matrix_checks,"source_nodes":len(paths),"matrix_max":matrix_error,"corner_max":maximum,"logical_edits":7,"edited_max":edit_max,"baked_parity":baked,"glb_sha256":meta["frames"][0]["sha256"],"cooked_sha256":sha(cooked),"source_sha256":digest}
            if a.output:a.output.mkdir(parents=True,exist_ok=True);shutil.copy2(cooked,a.output/cooked.name)
            print(label,results[label],flush=True)
    if a.output:(a.output/"results.json").write_text(json.dumps(results,indent=2)+"\n",encoding="utf-8")
    print("USD_NATIVE_TRANSFORM_STACK PASS",flush=True)
if __name__=="__main__":main()
