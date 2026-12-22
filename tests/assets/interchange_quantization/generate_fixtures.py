"""Independent glTF KHR_mesh_quantization fixtures with analytic transforms."""
import struct, base64, json, pathlib, copy
out=pathlib.Path(__file__).parent
doc={"asset":{"version":"2.0"},"extensionsUsed":["KHR_mesh_quantization"],
     "extensionsRequired":["KHR_mesh_quantization"],"buffers":[],"bufferViews":[],"accessors":[]}
data=bytearray()
def view(payload,stride=0):
    data.extend(b'\x00'*(-len(data)%4))
    off=len(data);data.extend(payload)
    d={"buffer":0,"byteOffset":off,"byteLength":len(payload)}
    if stride:d["byteStride"]=stride
    doc["bufferViews"].append(d);return len(doc["bufferViews"])-1
def put(values,type_,fmt="f",ctype=5126,normalized=False,vertex=False):
    width={"SCALAR":1,"VEC2":2,"VEC3":3,"VEC4":4,"MAT4":16}[type_]
    count=len(values)//width
    widthbytes=struct.calcsize("<"+fmt*width)
    stride=(widthbytes+3)&~3 if vertex else widthbytes
    payload=b"".join(struct.pack("<"+fmt*width,*values[i*width:(i+1)*width])+b"\0"*(stride-widthbytes) for i in range(count))
    v=view(payload,stride if stride!=widthbytes else 0)
    acc={"bufferView":v,"componentType":ctype,"count":count,"type":type_}
    if normalized:acc["normalized"]=True
    doc["accessors"].append(acc);return len(doc["accessors"])-1
p=put([-100,0,0,100,0,0,0,100,0],"VEC3","h",5122,vertex=True)
doc["accessors"][p].update(min=[-100,0,0],max=[100,100,0])
pu=put([0,0,0,255,0,0,0,255,0],"VEC3","B",5121,True,True)
doc["accessors"][pu].update(min=[0,0,0],max=[255,255,0])
n=put([0,64,110]*3,"VEC3","b",5120,True,True)
t=put([127,0,0,-128]*3,"VEC4","b",5120,True,True)
uv=put([-32768,32767,0,16384,32767,0],"VEC2","h",5122,True,True)
uvraw=put([2,4,0,1,7,9],"VEC2","B",5121,False,True)
badNormal=put([0,0,127]*3,"VEC3","B",5121,True,True)
zeroNormal=put([0,0,0]*3,"VEC3","b",5120,True,True)
badTangent=put([127,0,0,0]*3,"VEC4","b",5120,True,True)
ix=put([0,1,2],"SCALAR","H",5123)
j=put([0,0,0,0]*3,"VEC4","B",5121,vertex=True)
w=put([1,0,0,0]*3,"VEC4")
# Scale .01 in inverse bind maps raw signed SHORT geometry into metres.
ibm=put([.01,0,0,0, 0,.01,0,0, 0,0,.01,0, 0,0,0,1],"MAT4")
dp=put([0,0,50]*3,"VEC3","h",5122,vertex=True)
doc["accessors"][dp].update(min=[0,0,50],max=[0,0,50])
# Sparse signed BYTE normal displacement; only vertex 1 changes. Values
# are tightly packed independently of the vertex-array byteStride.
si=view(struct.pack("<B",1));sv=view(struct.pack("<bbb",0,16,0))
doc["accessors"].append({"componentType":5120,"normalized":True,"count":3,"type":"VEC3",
    "sparse":{"count":1,"indices":{"bufferView":si,"componentType":5121},"values":{"bufferView":sv}}})
sparseN=len(doc["accessors"])-1
times=put([0,2],"SCALAR")
doc["accessors"][times].update(min=[0],max=[2])
translations=put([2,0,0,4,0,0],"VEC3")
morphWeights=put([0,1],"SCALAR")
doc["meshes"]=[{"primitives":[{"attributes":{"POSITION":p,"NORMAL":n,"TANGENT":t,"TEXCOORD_0":uv},"indices":ix}]}]
doc["nodes"]=[{"translation":[2,0,0],"children":[1]},{"mesh":0,"scale":[.01,.01,.01]}]
doc["scene"]=0;doc["scenes"]=[{"nodes":[0]}]
doc["buffers"]=[{"byteLength":len(data),"uri":"data:application/octet-stream;base64,"+base64.b64encode(data).decode()}]
def write(name,d):
    (out/name).write_text(json.dumps(d,separators=(",",":"))+"\n",encoding="utf-8")
def changed(name,mod):
    d=copy.deepcopy(doc)
    a=d["meshes"][0]["primitives"][0]["attributes"]
    mod(d,a);write(name,d)
write("quantized_scene.gltf",doc)
def raw(d,a):
    a.update(POSITION=pu,TEXCOORD_0=uvraw)
    d["nodes"]=[{"mesh":0}];d["scenes"]=[{"nodes":[0]}]
changed("quantized_raw.gltf",raw)
def skin(d,a):
    a.update(JOINTS_0=j,WEIGHTS_0=w)
    d["nodes"]=[{"translation":[2,0,0]},{"mesh":0,"skin":0}]
    d["scenes"]=[{"nodes":[0,1]}]
    d["skins"]=[{"joints":[0],"inverseBindMatrices":ibm}]
    d["meshes"][0]["weights"]=[.25]
    d["meshes"][0]["primitives"][0]["targets"]=[{"POSITION":dp,"NORMAL":sparseN}]
    d["animations"]=[{"samplers":[{"input":times,"output":translations},{"input":times,"output":morphWeights}],
        "channels":[{"sampler":0,"target":{"node":0,"path":"translation"}},{"sampler":1,"target":{"node":1,"path":"weights"}}]}]
changed("quantized_skin_morph.gltf",skin)
changed("bad_no_declaration.gltf",lambda d,a:(d.pop("extensionsUsed"),d.pop("extensionsRequired")))
changed("bad_optional_quantization.gltf",lambda d,a:d.pop("extensionsRequired"))
changed("bad_undeclared_required.gltf",lambda d,a:d.pop("extensionsUsed"))
changed("bad_unknown_required.gltf",lambda d,a:(d["extensionsUsed"].append("EXT_black_engine_unknown_test"),d["extensionsRequired"].append("EXT_black_engine_unknown_test")))
changed("bad_normal_type.gltf",lambda d,a:a.update(NORMAL=badNormal))
changed("bad_zero_normal.gltf",lambda d,a:a.update(NORMAL=zeroNormal))
changed("bad_tangent_sign.gltf",lambda d,a:a.update(TANGENT=badTangent))
changed("bad_normal_normalized.gltf",lambda d,a:d["accessors"][n].pop("normalized"))
changed("bad_stride.gltf",lambda d,a:d["bufferViews"][d["accessors"][p]["bufferView"]].pop("byteStride"))
changed("bad_offset.gltf",lambda d,a:d["accessors"][p].update(byteOffset=2))
