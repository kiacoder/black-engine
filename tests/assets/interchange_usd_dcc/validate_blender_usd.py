"""Run unmodified Blender DCC export through public USD bridge and native runtime."""
import argparse, io, hashlib, json, math, shutil, struct, subprocess, sys, tempfile
from pathlib import Path
from PIL import Image

ROOT=Path(__file__).resolve().parents[3]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()

def validate_glb(path,oracle):
    raw=path.read_bytes()
    magic,version,length=struct.unpack_from("<4sII",raw)
    assert (magic,version,length)==(b"glTF",2,len(raw))
    js_size,typ=struct.unpack_from("<I4s",raw,12)
    assert typ==b"JSON"
    doc=json.loads(raw[20:20+js_size]);end=20+js_size
    bin_size,typ=struct.unpack_from("<I4s",raw,end)
    assert typ==b"BIN\0";blob=raw[end+8:end+8+bin_size]
    def data_view(index):
        b=doc["bufferViews"][index]
        return blob[b.get("byteOffset",0):b.get("byteOffset",0)+b["byteLength"]]
    def accessor(index):
        a=doc["accessors"][index];sz={"VEC2":2,"VEC3":3,"VEC4":4,"SCALAR":1}[a["type"]]
        fmt={5126:"f",5123:"H",5125:"I"}[a["componentType"]]
        start=a.get("byteOffset",0);stride=doc["bufferViews"][a["bufferView"]].get("byteStride",sz*struct.calcsize(fmt))
        raw=data_view(a["bufferView"])
        return [struct.unpack_from("<"+fmt*sz,raw,start+i*stride) for i in range(a["count"])]
    assert len(doc["meshes"])==1
    primitive=doc["meshes"][0]["primitives"][0]
    assert len(doc["meshes"][0]["primitives"])==1
    positions=accessor(primitive["attributes"]["POSITION"])
    uv=accessor(primitive["attributes"]["TEXCOORD_0"])
    normals=accessor(primitive["attributes"]["NORMAL"])
    assert len(positions)>=4 and len(positions)==len(uv)==len(normals)
    seen=set();maxpos=maxuv=0.
    for i,p in enumerate(positions):
        idx=min(range(len(oracle["points"])),key=lambda x:math.dist(p,oracle["points"][x]["position_y_up_m"]))
        exp=oracle["points"][idx];posdist=math.dist(p,exp["position_y_up_m"])
        uvdist=math.dist(uv[i],exp["uv_glTF_top_left"])
        assert posdist<2e-5 and uvdist<2e-6 and math.dist(normals[i],(0,1,0))<1e-6,(p,uv[i],normals[i],exp)
        maxpos=max(maxpos,posdist);maxuv=max(maxuv,uvdist);seen.add(idx)
    assert len(seen)==4
    indices=[i[0] for i in accessor(primitive["indices"])]
    assert len(indices)==6
    for a,b,c in zip(indices[::3],indices[1::3],indices[2::3]):
        v=tuple(positions[b][x]-positions[a][x] for x in range(3));w=tuple(positions[c][x]-positions[a][x] for x in range(3))
        assert v[2]*w[0]-v[0]*w[2]>0, "Inverted winding"
    material=doc["materials"][primitive["material"]]
    pbr=material["pbrMetallicRoughness"]
    assert abs(pbr["roughnessFactor"]-oracle["roughness"])<1e-6
    assert abs(pbr["metallicFactor"]-oracle["metallic"])<1e-6
    image=doc["images"][doc["textures"][pbr["baseColorTexture"]["index"]]["source"]]
    with Image.open(io.BytesIO(data_view(image["bufferView"]))) as decoded:
        assert decoded.size==(2,2)
        pixels=decoded.convert("RGBA").tobytes()
    expected=bytes(c for row in oracle["color_pixels_top_left_rows"] for rgb in row for c in (*rgb,255))
    assert pixels==expected,(pixels,expected)
    textures=[pixels]
    if "normal_glTF_pixels_top_left_rows" in oracle:
        image=doc["images"][doc["textures"][material["normalTexture"]["index"]]["source"]]
        with Image.open(io.BytesIO(data_view(image["bufferView"]))) as decoded:
            assert decoded.size==(2,2)
            normal_pixels=decoded.convert("RGBA").tobytes()
        expected_normal=bytes(c for row in oracle["normal_glTF_pixels_top_left_rows"] for rgb in row for c in (*rgb,255))
        assert normal_pixels==expected_normal, (normal_pixels,expected_normal)
        tangents=accessor(primitive["attributes"]["TANGENT"])
        assert len(tangents)==len(positions)
        # World-space geometric/UV derivatives independently reconstruct the
        # exact per-face glTF tangent basis at each corner.
        for a,b,c in zip(indices[::3],indices[1::3],indices[2::3]):
            e1=tuple(positions[b][i]-positions[a][i] for i in range(3))
            e2=tuple(positions[c][i]-positions[a][i] for i in range(3))
            d1=tuple(uv[b][i]-uv[a][i] for i in range(2))
            d2=tuple(uv[c][i]-uv[a][i] for i in range(2))
            determinant=d1[0]*d2[1]-d1[1]*d2[0]
            assert abs(determinant)>1e-8
            tangent=tuple((e1[i]*d2[1]-e2[i]*d1[1])/determinant for i in range(3))
            tangent=tuple(x/math.sqrt(sum(y*y for y in tangent)) for x in tangent)
            bitangent=tuple((e2[i]*d1[0]-e1[i]*d2[0])/determinant for i in range(3))
            cross=(tangent[2],0,-tangent[0])
            handedness=1 if sum(x*y for x,y in zip(cross,bitangent))>0 else -1
            for i in (a,b,c):
                assert math.dist(tangents[i][:3],tangent)<2e-6 and tangents[i][3]==handedness,(tangents[i],tangent,handedness)
        textures.append(normal_pixels)
    return textures,maxpos,maxuv

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for n in ("inspector","cook","player"):parser.add_argument("--"+n,type=Path,required=True)
    src=parser.add_mutually_exclusive_group(required=True)
    src.add_argument("--blender",type=Path)
    src.add_argument("--fixtures",type=Path,help="Existing untouched Blender exports and independent oracle; copied into a private temp directory")
    parser.add_argument("--usd-python",type=Path,default=Path(sys.executable))
    a=parser.parse_args()
    for n in ("blender","fixtures","inspector","cook","player","usd_python"):
        if getattr(a,n) is not None:setattr(a,n,getattr(a,n).resolve(strict=True))
    with tempfile.TemporaryDirectory(prefix="usd-dcc-regression-") as tmp, tempfile.TemporaryDirectory(prefix="usd-dcc-cooked-only-") as standalone:
        root=Path(tmp);out=Path(standalone)
        if a.blender:
            subprocess.run([str(a.blender),"--background","--factory-startup","--disable-autoexec","--python-exit-code","17","--python",str(Path(__file__).with_name("generate_blender_usd.py")),"--",tmp],check=True,capture_output=True,timeout=60)
        else:
            shutil.copytree(a.fixtures,root,dirs_exist_ok=True)
        all_hashes={}
        refused=[]
        lanes=[("base",root,("usda","usdc","usd","usdz"))]
        if (root/"normal").is_dir():
            lanes.append(("normal",root/"normal",("usda","usdz")))
        for lane,folder,exts in lanes:
          oracle=json.loads((folder/"oracle.json").read_text())
          all_hashes[lane]={}
          for ext in exts:
            label=lane+"-"+ext
            source=folder/ext/("asymmetric."+ext)
            before={p:sha(p) for p in (folder/ext).rglob("*") if p.is_file()}
            generated=root/(label+"-out")
            bridge=subprocess.run([str(a.usd_python),str(ROOT/"tools/usd_import_bridge.py"),str(source),"--output",str(generated)],
                capture_output=True,text=True,timeout=60)
            assert before=={p:sha(p) for p in (folder/ext).rglob("*") if p.is_file()}
            if bridge.returncode:
                assert not generated.exists(), "Failed import published output"
                refused.append((label,bridge.stderr.strip()))
                print("REFUSED",label,bridge.stderr.strip(),flush=True)
                continue
            glb=generated/"frame-000000.glb"
            manifest=json.loads((generated/"manifest.json").read_text())
            assert manifest["source_sha256"]==before[source]
            assert manifest["frames"][0]["sha256"]==sha(glb)
            expected,maxp,maxuv=validate_glb(glb,oracle)
            subprocess.run([str(a.inspector),"--parts",str(glb)],check=True,capture_output=True,timeout=60)
            cooked=out/(label+".bchar")
            report=subprocess.check_output([str(a.cook),"cook-static",str(glb),str(cooked)],text=True,timeout=60)
            assert "Triangles: 2" in report and "Parts: 1" in report and f"Embedded material bytes: {oracle['image_rgba_bytes']}" in report,report
            for pixels in expected:assert cooked.read_bytes().count(pixels)==1
            all_hashes[lane][ext]={"source":before[source],"glb":sha(glb),"cook":sha(cooked)}
            print("PASS",label,"position_error_m",maxp,"uv_error",maxuv,all_hashes[lane][ext],flush=True)
        # Native files are in separate directory, all authoring/export files
        # and GLBs are removed before invoking the runtime.
        shutil.rmtree(root)
        for cooked in out.glob("*.bchar"):
            report=subprocess.check_output([str(a.player),str(cooked)],text=True,cwd=out,timeout=60)
            assert "SELF_CONTAINED_CPU_PLAYBACK PASS" in report, report
            print("PASS native source-free playback",cooked.name,flush=True)
        if refused:return 2
        for group in all_hashes.values():
            assert len({v["glb"] for v in group.values()})==1
            assert len({v["cook"] for v in group.values()})==1
        print("PASS all DCC containers identical native geometry/material payloads")
    return 0
if __name__=="__main__":sys.exit(main())
