"""Static USD image-coordinate graph and per-material UV chart qualification."""
from pathlib import Path
import argparse,hashlib,io,json,math,shutil,struct,subprocess,sys,tempfile
from PIL import Image
from pxr import Sdf,Usd,UsdGeom,UsdShade,Gf,Vt,UsdUtils
ROOT=Path(__file__).resolve().parents[1]
FIX=ROOT/"tests/assets/interchange_usd/textures/lib/images"
BRIDGE=ROOT/"tools/usd_import_bridge.py"

def run(args,expect=0):
    p=subprocess.run([str(x) for x in args],capture_output=True,text=True,timeout=60)
    assert p.returncode==expect,(args,p.returncode,p.stdout,p.stderr)
    return p.stdout+p.stderr

def material(stage,path,uv,ops,normal=False):
    m=UsdShade.Material.Define(stage,path)
    def shader(name,id):
        s=UsdShade.Shader.Define(stage,path+"/"+name);s.CreateIdAttr(id);return s
    def connect(inp,out):assert inp.ConnectToSource(out)
    surf=shader("Surface","UsdPreviewSurface")
    connect(m.CreateSurfaceOutput(),surf.CreateOutput("surface",Sdf.ValueTypeNames.Token))
    reader=shader("Reader","UsdPrimvarReader_float2")
    reader.CreateInput("varname",Sdf.ValueTypeNames.Token).Set(uv)
    out=reader.CreateOutput("result",Sdf.ValueTypeNames.Float2)
    for i,(scale,angle,offset) in enumerate(ops):
        t=shader("Transform"+str(i),"UsdTransform2d")
        connect(t.CreateInput("in",Sdf.ValueTypeNames.Float2),out)
        t.CreateInput("scale",Sdf.ValueTypeNames.Float2).Set(Gf.Vec2f(*scale))
        t.CreateInput("rotation",Sdf.ValueTypeNames.Float).Set(angle)
        t.CreateInput("translation",Sdf.ValueTypeNames.Float2).Set(Gf.Vec2f(*offset))
        out=t.CreateOutput("result",Sdf.ValueTypeNames.Float2)
    for name,file,space,ws,wt in (("base","base.png","sRGB","repeat","clamp"),("mr","mr.png","raw","repeat","clamp"))+((("normal","normal.png","raw","clamp","repeat"),) if normal else ()):
        s=shader(name,"UsdUVTexture")
        s.CreateInput("file",Sdf.ValueTypeNames.Asset).Set(Sdf.AssetPath("images/"+file))
        s.CreateInput("sourceColorSpace",Sdf.ValueTypeNames.Token).Set(space)
        s.CreateInput("wrapS",Sdf.ValueTypeNames.Token).Set(ws)
        s.CreateInput("wrapT",Sdf.ValueTypeNames.Token).Set(wt)
        connect(s.CreateInput("st",Sdf.ValueTypeNames.Float2),out)
        if name=="base":
            rgb=s.CreateOutput("rgb",Sdf.ValueTypeNames.Float3)
            for sem in ("diffuseColor","emissiveColor"):connect(surf.CreateInput(sem,Sdf.ValueTypeNames.Color3f),rgb)
        elif name=="mr":
            for sem,channel in (("metallic","b"),("roughness","g"),("opacity","a")):
                connect(surf.CreateInput(sem,Sdf.ValueTypeNames.Float),s.CreateOutput(channel,Sdf.ValueTypeNames.Float))
            surf.CreateInput("opacityThreshold",Sdf.ValueTypeNames.Float).Set(.5)
        else:
            s.CreateInput("scale",Sdf.ValueTypeNames.Float4).Set(Gf.Vec4f(2,2,2,1))
            s.CreateInput("bias",Sdf.ValueTypeNames.Float4).Set(Gf.Vec4f(-1,-1,-1,0))
            connect(surf.CreateInput("normal",Sdf.ValueTypeNames.Normal3f),s.CreateOutput("rgb",Sdf.ValueTypeNames.Float3))
    return m

# Use a separate scalar oracle in authored order (and no importer helpers).
def uv_oracle(uv,ops):
    u,v=uv
    for (sx,sy),ang,(ox,oy) in ops:
        x,y=sx*u,sy*v
        c,s=math.cos(math.radians(ang)),math.sin(math.radians(ang))
        u,v=c*x-s*y+ox,s*x+c*y+oy
    return u,v
OPS_A=(((2.,.5),0.,(.25,.125)),((.5,2.),0.,(.125,-.25)))
OPS_B=(((-2.,.5),90.,(.25,.125)),((.5,2.),90.,(.125,-.25)))
OPS_C=(((1.5,.75),33.,(.4,-.2)),((.5,1.25),-17.,(-.15,.25)))

def fixture(path,kind,expanded=False):
    stage=Usd.Stage.CreateNew(str(path));UsdGeom.SetStageUpAxis(stage,UsdGeom.Tokens.y);UsdGeom.SetStageMetersPerUnit(stage,1.)
    mesh=UsdGeom.Mesh.Define(stage,"/Panel")
    multi=kind=="PartitionedCharts"
    pts=[(0,0,0),(1,0,0),(1,0,-1),(0,0,-1)]
    if multi:pts.extend([(2,0,0),(2,0,-1)])
    faces=[0,1,2,3]+([1,4,5,2] if multi else [])
    mesh.CreatePointsAttr(Vt.Vec3fArray([Gf.Vec3f(*p) for p in pts]))
    mesh.CreateFaceVertexCountsAttr([4]*(2 if multi else 1));mesh.CreateFaceVertexIndicesAttr(faces)
    mesh.CreateSubdivisionSchemeAttr(UsdGeom.Tokens.none)
    primvars=UsdGeom.PrimvarsAPI(mesh)
    chartA=[(p[0],-p[2]) for p in pts]
    chartB=[(p[0]*.5+.25,-p[2]*2-.5) for p in pts]
    opsA=OPS_C if kind=="FreeRotation" else OPS_A
    opsB=OPS_B
    def chart(name,src,ops,indexed=False):
        values=[uv_oracle(q,ops) for q in src] if expanded else src
        pv=primvars.CreatePrimvar(name,Sdf.ValueTypeNames.Float2Array if multi and name=="st" else Sdf.ValueTypeNames.TexCoord2fArray,UsdGeom.Tokens.vertex)
        if indexed:
            pv.Set(Vt.Vec2fArray([Gf.Vec2f(*q) for q in reversed(values)]));pv.SetIndices(Vt.IntArray(list(reversed(range(len(values))))))
        else:pv.Set(Vt.Vec2fArray([Gf.Vec2f(*q) for q in values]))
    chart("st",chartA,opsA)
    normal=kind!="FreeRotation"
    ma=material(stage,"/A","st",() if expanded else opsA,normal)
    if multi:
        chart("UVW",chartB,opsB,True)
        mb=material(stage,"/B","UVW",() if expanded else opsB,False)
        api=UsdShade.MaterialBindingAPI.Apply(mesh.GetPrim())
        for name,idx,m in (("Left",0,ma),("Right",1,mb)):
            sub=api.CreateMaterialBindSubset(name,[idx])
            UsdShade.MaterialBindingAPI.Apply(sub.GetPrim()).Bind(m)
        api.SetMaterialBindSubsetsFamilyType(UsdGeom.Tokens.partition)
    else:UsdShade.MaterialBindingAPI.Apply(mesh.GetPrim()).Bind(ma)
    stage.GetRootLayer().Save();stage=None

def glb(path):
    raw=path.read_bytes();assert raw[:4]==b"glTF"
    length=struct.unpack_from("<I",raw,12)[0];doc=json.loads(raw[20:20+length]);binary=raw[28+length:]
    def view(i):
        x=doc["bufferViews"][i];lo=x.get("byteOffset",0);return binary[lo:lo+x["byteLength"]]
    def attr(p,name):
        a=doc["accessors"][p["attributes"][name]];w={"VEC2":2,"VEC3":3,"VEC4":4}[a["type"]]
        values=struct.unpack("<"+"f"*(a["count"]*w),view(a["bufferView"]))
        return [tuple(values[i:i+w]) for i in range(0,len(values),w)]
    return doc,attr,view

def verify(path,kind):
    doc,attr,view=glb(path);parts=0;worst=0.;tan=0
    for m in doc["meshes"]:
        for p in m["primitives"]:
            parts+=1;mat=doc["materials"][p["material"]]
            material=mat["name"];ops=OPS_B if material=="/B" else (OPS_C if kind=="FreeRotation" else OPS_A)
            for pos,uv in zip(attr(p,"POSITION"),attr(p,"TEXCOORD_0")):
                x,_,z=pos
                source=(x*.5+.25,-z*2-.5) if material=="/B" else (x,-z)
                u,v=uv_oracle(source,ops);e=math.dist(uv,(u,1-v));worst=max(worst,e);assert e<2e-6,(kind,material,uv,(u,1-v))
            if "normalTexture" in mat:
                for t in attr(p,"TANGENT"):
                    assert math.dist(t,(1.,0.,0.,-1.))<1e-7,t;tan+=1
                tex=doc["textures"][mat["normalTexture"]["index"]];im=doc["images"][tex["source"]]
                with Image.open(io.BytesIO(view(im["bufferView"]))) as actual,Image.open(FIX/"normal.png") as original:
                    want=[(r,255-g,b,255) for r,g,b,a in original.convert("RGBA").get_flattened_data()]
                    assert list(actual.convert("RGBA").get_flattened_data())==want
    assert parts==(2 if kind=="PartitionedCharts" else 1),parts
    return {"parts":parts,"max_uv_error":worst,"tangent_checks":tan,"sha256":hashlib.sha256(path.read_bytes()).hexdigest()}

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("--inspector",type=Path,required=True)
    p.add_argument("--strict",action="store_true");p.add_argument("--output",type=Path)
    a=p.parse_args();results={}
    with tempfile.TemporaryDirectory(prefix="usd-uv-chart-") as tmp:
        base=Path(tmp);shutil.copytree(FIX,base/"images")
        def go(src,out,expect=0):
            # Current strict worker grants only a single immutable input file;
            # loose external dependencies are qualified in the ordinary worker
            # while the same complete closure is verified under strict USDZ.
            if a.strict and expect and src.suffix.lower()!=".usdz":
                package=src.with_suffix(".usdz")
                assert UsdUtils.CreateNewUsdzPackage(Sdf.AssetPath(str(src)),str(package))
                src=package
            cmd=[sys.executable,BRIDGE,src,"--output",out]
            if a.strict and src.suffix.lower()==".usdz":cmd.append("--strict-isolation")
            msg=run(cmd,expect)
            if expect:assert not out.exists();return msg.strip().splitlines()[-1]
            return out/"frame-000000.glb"
        for k in ("AxisAligned","FreeRotation","PartitionedCharts"):
            source=base/(k+".usda");fixture(source,k);dest=base/(k+"-out");path=go(source,dest)
            r=verify(path,k);text=run([a.inspector,"--parts",path])
            assert f"Parts: {r['parts']}" in text and f"Total vertices: {r['parts']*6}" in text,text
            r["native_inspector"]=True
            direct=base/(k+"-control.usda");fixture(direct,k,True);other=go(direct,base/(k+"-control-out"))
            if k!="FreeRotation":assert path.read_bytes()==other.read_bytes(),k
            r["expanded_control_byte_equal"]=path.read_bytes()==other.read_bytes()
            # Actual SDK encoding roundtrip and package dependencies.
            layer=Sdf.Layer.FindOrOpen(str(source));hashes=[]
            for ext in (".usd",".usdc"):
                target=source.with_suffix(ext);assert layer.Export(str(target))
                hashes.append(hashlib.sha256(go(target,base/(k+ext+"-out")).read_bytes()).hexdigest())
            package=source.with_suffix(".usdz")
            assert UsdUtils.CreateNewUsdzPackage(Sdf.AssetPath(str(source)),str(package))
            hashes.append(hashlib.sha256(go(package,base/(k+"-usdz-out")).read_bytes()).hexdigest())
            assert all(h==r["sha256"] for h in hashes),hashes
            r["containers"]=4
            r["strict_usdz"]=a.strict
            results[k]=r
            if a.output:
                a.output.mkdir(parents=True,exist_ok=True);shutil.copy2(path,a.output/(k+".glb"));shutil.copy2(other,a.output/(k+"-control.glb"))
            print("PASS",k,json.dumps(r),flush=True)
        negatives={}
        for i,k in enumerate(("cycle","animatedScale","singularScale","differentTransform","badInput","normalRotation","orphanChart","blockedIndex","depth")):
            name=base/("bad-"+k+".usda");fixture(name,"AxisAligned" if k!="orphanChart" else "PartitionedCharts")
            st=Usd.Stage.Open(str(name));tr=UsdShade.Shader(st.GetPrimAtPath("/A/Transform0"))
            if k=="cycle":tr.GetInput("in").ConnectToSource(UsdShade.Shader(st.GetPrimAtPath("/A/Transform1")).GetOutput("result"))
            elif k=="animatedScale":tr.GetInput("scale").Set(Gf.Vec2f(2,3),Usd.TimeCode(1))
            elif k=="singularScale":tr.GetInput("scale").Set(Gf.Vec2f(0,1))
            elif k=="differentTransform":UsdShade.Shader(st.GetPrimAtPath("/A/base")).GetInput("st").ConnectToSource(tr.GetOutput("result"))
            elif k=="badInput":tr.CreateInput("mystery",Sdf.ValueTypeNames.Float).Set(1.)
            elif k=="normalRotation":tr.GetInput("rotation").Set(45.)
            elif k=="orphanChart":UsdGeom.PrimvarsAPI(st.GetPrimAtPath("/Panel")).CreatePrimvar("Extra",Sdf.ValueTypeNames.TexCoord2fArray,UsdGeom.Tokens.constant).Set(Vt.Vec2fArray([Gf.Vec2f(0,0)]))
            elif k=="blockedIndex":
                uv=UsdGeom.PrimvarsAPI(st.GetPrimAtPath("/Panel")).GetPrimvar("st");uv.SetIndices(Vt.IntArray([0,1,2,99999]))
            else:
                out=UsdShade.Shader(st.GetPrimAtPath("/A/Reader")).GetOutput("result")
                for j in range(9):
                    s=UsdShade.Shader.Define(st,f"/A/Deep{j}");s.CreateIdAttr("UsdTransform2d");s.CreateInput("in",Sdf.ValueTypeNames.Float2).ConnectToSource(out);out=s.CreateOutput("result",Sdf.ValueTypeNames.Float2)
                tr.GetInput("in").ConnectToSource(out)
            st.GetRootLayer().Save();st=None
            digest=hashlib.sha256(name.read_bytes()).hexdigest()
            negatives[k]=go(name,base/("bad"+str(i)+"-out"),2)
            assert hashlib.sha256(name.read_bytes()).hexdigest()==digest
        results["negative_cases"]=negatives
        print("PASS malformed",json.dumps(negatives),flush=True)
    if a.output:(a.output/"results.json").write_text(json.dumps(results,indent=2))
if __name__=="__main__":main()
