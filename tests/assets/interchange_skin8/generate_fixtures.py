"""Independent 8-influence glTF binary/accessor fixtures, exact CPU oracle."""
import struct, base64, json, pathlib, copy, zlib
out=pathlib.Path(__file__).parent
doc={"asset":{"version":"2.0"},"buffers":[],"bufferViews":[],"accessors":[]}
data=bytearray()
def view(payload):
    data.extend(b'\x00'*(-len(data)%4))
    off=len(data);data.extend(payload)
    doc["bufferViews"].append({"buffer":0,"byteOffset":off,"byteLength":len(payload)})
    return len(doc["bufferViews"])-1
def put(values,type_,fmt="f",ctype=5126,normalized=False):
    width={"SCALAR":1,"VEC2":2,"VEC3":3,"VEC4":4}[type_]
    v=view(struct.pack("<"+fmt*len(values),*values))
    acc={"bufferView":v,"componentType":ctype,"count":len(values)//width,"type":type_}
    if normalized:acc["normalized"]=True
    doc["accessors"].append(acc);return len(doc["accessors"])-1
p=put([0,0,0,1,0,0,0,1,0],"VEC3")
doc["accessors"][p].update(min=[0,0,0],max=[1,1,0])
n=put([0,0,1]*3,"VEC3")
t=put([1,0,0,1]*3,"VEC4")
uv=put([0,0,1,0,0,1],"VEC2")
ix=put([0,1,2],"SCALAR","H",5123)
j0=put([0,1,2,3]*3,"VEC4","B",5121)
j1=put([4,5,6,7]*3,"VEC4","H",5123)
w0=put([.125]*12,"VEC4")
w1=put([.125]*12,"VEC4")
q0=put([20,30,40,50]*3,"VEC4","B",5121,True)
q1=put([10,20,30,55]*3,"VEC4","B",5121,True)
# Both sets use different allowed joint component types; U16 weight example
# puts all positive influence mass in the secondary stream.
z0=put([0]*12,"VEC4","H",5123,True)
z1=put([0,0,0,65535]*3,"VEC4","H",5123,True)
one0=put([65535,0,0,0]*3,"VEC4","H",5123,True)
bad_j1=put([4,5,6,8]*3,"VEC4","B",5121)
bad_w1=put([.12]*12,"VEC4")
negative=put([-.1,.2,.2,.2]*3,"VEC4")
times=put([0,2],"SCALAR")
doc["accessors"][times].update(min=[0],max=[2])
translations=put([7,0,0,14,0,0],"VEC3")
delta=put([0,0,.5]*3,"VEC3")
doc["accessors"][delta].update(min=[0,0,.5],max=[0,0,.5])
morphWeights=put([0,1],"SCALAR")
# 4x4 RGBA original alternating light/dark checker; PNG encoded by stdlib.
def chunk(tag,body):
    return struct.pack(">I",len(body))+tag+body+struct.pack(">I",zlib.crc32(tag+body)&0xffffffff)
rows=b"".join(b"\0"+b"".join(bytes((40,90,120,255) if (x+y)%2 else (210,225,230,255)) for x in range(4)) for y in range(4))
png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack(">IIBBBBB",4,4,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(rows))+chunk(b'IEND',b'')
doc["images"]=[{"uri":"data:image/png;base64,"+base64.b64encode(png).decode()}]
doc["textures"]=[{"source":0}]
doc["materials"]=[{"name":"Checker","pbrMetallicRoughness":{"baseColorTexture":{"index":0},"metallicFactor":0,"roughnessFactor":.7}}]
# Eight joints share a common hierarchy root with identity transform (node8).
# Each is explicitly translated along +X by its palette index.
doc["nodes"]=[{"name":"Joint"+str(i),"translation":[i,0,0]} for i in range(8)]
doc["nodes"].extend([{"name":"Root","children":list(range(8))},{"name":"Mesh","mesh":0,"skin":0}])
doc["skins"]=[{"joints":list(range(8)),"skeleton":8}]
doc["scene"]=0;doc["scenes"]=[{"nodes":[8,9]}]
attrs={"POSITION":p,"NORMAL":n,"TANGENT":t,"TEXCOORD_0":uv,
       "JOINTS_0":j0,"WEIGHTS_0":w0,"JOINTS_1":j1,"WEIGHTS_1":w1}
doc["meshes"]=[{"primitives":[{"attributes":attrs,"indices":ix,"material":0}]}]
doc["animations"]=[{"name":"Joint7Motion","samplers":[{"input":times,"output":translations}],
    "channels":[{"sampler":0,"target":{"node":7,"path":"translation"}}]}]
doc["buffers"]=[{"byteLength":len(data),"uri":"data:application/octet-stream;base64,"+base64.b64encode(data).decode()}]
def write(name,d):
    (out/name).write_text(json.dumps(d,separators=(",",":"))+"\n",encoding="utf-8")
def changed(name,mod):
    d=copy.deepcopy(doc)
    a=d["meshes"][0]["primitives"][0]["attributes"]
    mod(d,a);write(name,d)
write("eight_float.gltf",doc)
changed("eight_quantized.gltf",lambda d,a:a.update(WEIGHTS_0=q0,WEIGHTS_1=q1))
changed("zero_primary.gltf",lambda d,a:a.update(WEIGHTS_0=z0,WEIGHTS_1=z1))
changed("zero_secondary.gltf",lambda d,a:a.update(WEIGHTS_0=one0,WEIGHTS_1=z0))
changed("bad_duplicate.gltf",lambda d,a:a.update(JOINTS_1=j0))
changed("bad_joint.gltf",lambda d,a:a.update(JOINTS_1=bad_j1))
changed("bad_joint_zero.gltf",lambda d,a:a.update(JOINTS_1=bad_j1,WEIGHTS_0=one0,WEIGHTS_1=z0))
changed("bad_missing.gltf",lambda d,a:a.pop("WEIGHTS_1"))
changed("bad_sum.gltf",lambda d,a:a.update(WEIGHTS_1=bad_w1))
changed("bad_negative.gltf",lambda d,a:a.update(WEIGHTS_1=negative))
changed("bad_third_set.gltf",lambda d,a:a.update(JOINTS_2=j1,WEIGHTS_2=w1))
def add_morph(d,a):
    d["meshes"][0].update(weights=[.25],extras={"targetNames":["Raise"]})
    d["meshes"][0]["primitives"][0]["targets"]=[{"POSITION":delta}]
    d["animations"][0]["samplers"].append({"input":times,"output":morphWeights})
    d["animations"][0]["channels"].append({"sampler":1,"target":{"node":9,"path":"weights"}})
changed("eight_morph.gltf",add_morph)
