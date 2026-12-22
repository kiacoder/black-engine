#!/usr/bin/env python3
"""Independent byte/UV oracle for a source-free textured native geometry cache.

The fixture is authored directly as glTF 2.0, using tiny RGBA PNGs generated
with the Python standard library. The expected bytes are deliberately listed
here rather than read from the USD bridge's GLB or manifest. Optional --usd-cache
compares separately cooked USD output to the same material expectations.
"""
import argparse
import binascii
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import zlib

BASE = [32,64,96,44, 128,160,192,88, 224,96,32,135, 10,240,100,183]
MR = [255,22,33,255, 255,66,77,255, 255,111,123,255, 255,159,171,255]
NORMAL = [130,65,230,255, 90,175,240,255, 210,145,220,255, 80,45,210,255]
EMISSIVE = [32,64,96,255, 128,160,192,255, 224,96,32,255, 10,240,100,255]
EXPECTED = {
    "base_color": ("srgb","repeat","clamp",BASE),
    "metallic_roughness": ("linear","repeat","clamp",MR),
    "normal": ("linear","clamp","repeat",NORMAL),
    "emissive": ("srgb","repeat","clamp",EMISSIVE),
}
UVS = [(0.,1.),(1.,1.),(1.,0.),(0.,0.)]
def require(condition, label):
    if not condition:
        raise AssertionError(label)

def png_chunk(tag, body):
    return struct.pack(">I",len(body))+tag+body+struct.pack(">I",binascii.crc32(tag+body)&0xffffffff)

def png(pixels, width=2, height=2):
    rgba=bytes(pixels)
    require(len(rgba)==width*height*4,"fixture RGBA extent")
    row=width*4
    raw=b"".join(b"\0"+rgba[y*row:(y+1)*row] for y in range(height))
    return (b"\x89PNG\r\n\x1a\n"+
            png_chunk(b"IHDR",struct.pack(">IIBBBBB",width,height,8,6,0,0,0))+
            png_chunk(b"IDAT",zlib.compress(raw))+png_chunk(b"IEND",b""))

def make_reference(path, large=False):
    """Analytic +Y-facing unit quad, glTF top-left UV convention."""
    data=bytearray()
    views=[]
    def add(blob):
        while len(data)%4:
            data.append(0)
        views.append({"buffer":0,"byteOffset":len(data),"byteLength":len(blob)})
        data.extend(blob)
        return len(views)-1
    positions=[0,0,0, 1,0,0, 1,0,-1, 0,0,-1]
    normal=[0,1,0]*4
    tangent=[1,0,0,-1]*4  # V reversal requires bitangent +Z.
    attrs=[positions,normal,[q for row in UVS for q in row],tangent]
    accessors=[]
    for values,kind in zip(attrs,["VEC3","VEC3","VEC2","VEC4"]):
        view=add(struct.pack("<"+"f"*len(values),*values))
        accessors.append({"bufferView":view,"componentType":5126,"count":4,"type":kind})
    indices=[0,1,2,0,2,3]
    accessors.append({"bufferView":add(struct.pack("<6H",*indices)),"componentType":5123,"count":6,"type":"SCALAR"})
    images=[]
    for i,(_,_,_,pixels) in enumerate(EXPECTED.values()):
        image=(png(BASE[:4]*25,5,5) if large and i==0 else png(pixels))
        images.append({"bufferView":add(image),"mimeType":"image/png"})
    tex=[{"sampler":(1 if i==2 else 0),"source":i} for i in range(4)]
    doc={
        "asset":{"version":"2.0"},
        "scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"name":"IndependentPanel","mesh":0}],
        "buffers":[{"byteLength":len(data)}],"bufferViews":views,"accessors":accessors,
        "meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2,"TANGENT":3},"indices":4,"material":0}]}],
        "samplers":[{"wrapS":10497,"wrapT":33071},{"wrapS":33071,"wrapT":10497}],
        "images":images,"textures":tex,
        "materials":[{"pbrMetallicRoughness":{"baseColorFactor":[1,1,1,1],"metallicFactor":1,"roughnessFactor":1,
                    "baseColorTexture":{"index":0},"metallicRoughnessTexture":{"index":1}},
                    "normalTexture":{"index":2,"scale":1},"emissiveTexture":{"index":3},"emissiveFactor":[1,1,1],
                    "alphaMode":"MASK","alphaCutoff":.5}],
    }
    text=json.dumps(doc,separators=(",",":")).encode()
    text+=b" "*(-len(text)%4);data.extend(b"\0"*(-len(data)%4))
    with path.open("xb") as f:
        f.write(struct.pack("<III",0x46546c67,2,28+len(text)+len(data)))
        f.write(struct.pack("<II",len(text),0x4e4f534a));f.write(text)
        f.write(struct.pack("<II",len(data),0x004e4942));f.write(data)
def run(exe,*args,ok=True):
    p=subprocess.run([str(exe),*(str(x) for x in args)],capture_output=True,text=True,timeout=60)
    if ok:
        require(p.returncode==0,f"{args}: {p.stderr}")
    else:
        require(p.returncode!=0 and not p.stdout,f"Unexpected successful/partial receipt: {args}")
    return p.stdout

def fnv(bs):
    value=14695981039346656037
    for b in bs:
        value=((value^b)*1099511628211)&0xffffffffffffffff
    return f"{value:016x}"
def receipt(exe,cache):
    result=json.loads(run(exe,"materials",cache,0))
    require(result["schema"]=="black.geometry-cache.material-receipt.v1","receipt schema")
    require(result["part_count"]==1 and len(result["parts"])==1,"one expected mesh partition")
    single=json.loads(run(exe,"materials",cache,0,0))
    require(single==result,"explicit part selection parity")
    run(exe,"materials",cache,1,ok=False)
    run(exe,"materials",cache,"-1",ok=False)
    run(exe,"materials",cache,0,1,ok=False)
    return result
def validate(result, large=False):
    part=result["parts"][0]
    require(part["triangles"]==2,"quad triangle count")
    require(part["vertices"]>=4 and part["vertices"]<=6,"quad split vertex count")
    require({tuple(x) for x in part["uv0"]["values"]}==set(UVS),"UV chart orientation")
    require({tuple(x) for x in part["normals"]["values"]}=={(0.,1.,0.)},"normal orientation")
    require({tuple(x) for x in part["tangents"]["values"]}=={(1.,0.,0.,-1.)},"tangent basis and handedness")
    m=part["material"]
    require(m["base_color_factor"]==[1,1,1,1] and m["metallic_factor"]==1 and m["roughness_factor"]==1 and
            m["normal_scale"]==1 and m["emissive_factor"]==[1,1,1],"native material factors")
    require(m["alpha_mode"]=="mask" and m["alpha_cutoff"]==.5 and not m["double_sided"],"coverage mode")
    for key,(encoding,wrap_u,wrap_v,pixels) in EXPECTED.items():
        image=m[key]
        if large and key=="base_color":
            raw=BASE[:4]*25
            require((image["width"],image["height"],image["rgba_byte_count"])==(5,5,100),"large image extent")
            require(image["rgba8"] is None,"large image bytes must be omitted")
        else:
            raw=pixels
            require((image["width"],image["height"],image["rgba_byte_count"])==(2,2,16),f"{key} dimensions")
            require(image["rgba8"]==raw,f"{key} exact RGBA")
        require((image["encoding"],image["wrap_u"],image["wrap_v"])==(encoding,wrap_u,wrap_v),f"{key} semantic encoding/wrap")
        require(image["rgba_fnv1a64"]==fnv(raw),f"{key} pixel-byte checksum")
    return m
def native_reference(exe,directory,large=False):
    directory.mkdir()
    glb=directory/"reference.glb";seq=directory/"sequence.tsv";cache=directory/"reference.bgcache"
    make_reference(glb,large)
    seq.write_text("BLACK_GEOMETRY_CACHE_V1\nexplicit\n0\treference.glb\n",encoding="ascii",newline="\n")
    run(exe,"pack",seq,cache)
    glb.unlink();seq.unlink()
    run(exe,"play",cache)
    r=receipt(exe,cache);validate(r,large)
    (directory/"receipt.json").write_text(json.dumps(r,indent=2,sort_keys=True)+"\n",encoding="utf-8",newline="\n")
    return cache,r
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache-exe",required=True,type=Path)
    parser.add_argument("--output",required=True,type=Path)
    parser.add_argument("--usd-cache",type=Path)
    a=parser.parse_args()
    exe=a.cache_exe.resolve(strict=True)
    a.output.mkdir(parents=True,exist_ok=False)
    cache,r=native_reference(exe,a.output/"reference")
    native_reference(exe,a.output/"bounded-report",True)
    result={"format":"black.geometry-cache.material-oracle.v1","reference_sha256":hashlib.sha256(cache.read_bytes()).hexdigest(),
            "material_pixel_digests":{k:r["parts"][0]["material"][k]["rgba_fnv1a64"] for k in EXPECTED},
            "source_free":True,"large_report_pixels_omitted":True}
    if a.usd_cache:
        r2=receipt(exe,a.usd_cache);validate(r2)
        require(r["parts"][0]["material"]==r2["parts"][0]["material"],"independent glTF/actual USD material receipt parity")
        (a.output/"usd-receipt.json").write_text(json.dumps(r2,indent=2,sort_keys=True)+"\n",encoding="utf-8",newline="\n")
        result["usd_cache_sha256"]=hashlib.sha256(a.usd_cache.read_bytes()).hexdigest()
        result["usd_material_receipt_identical"]=True
    (a.output/"result.json").write_text(json.dumps(result,indent=2,sort_keys=True)+"\n",encoding="utf-8",newline="\n")
    print(json.dumps(result,sort_keys=True))
if __name__=="__main__":
    main()
