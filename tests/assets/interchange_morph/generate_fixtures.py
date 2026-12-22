"""Independent glTF morph fixture with exact analytic expectations and malformed cases."""
import struct, base64, json, pathlib, copy
out=pathlib.Path(__file__).parent
doc={"asset":{"version":"2.0"},"buffers":[],"bufferViews":[],"accessors":[]}
data=bytearray()
def view(payload):
    data.extend(b'\x00'*(-len(data)%4))
    off=len(data);data.extend(payload)
    doc["bufferViews"].append({"buffer":0,"byteOffset":off,"byteLength":len(payload)})
    return len(doc["bufferViews"])-1
def put(values,type_,fmt="f",ctype=5126):
    width={"SCALAR":1,"VEC3":3,"VEC4":4}[type_]
    v=view(struct.pack("<"+fmt*len(values),*values))
    acc={"bufferView":v,"componentType":ctype,"count":len(values)//width,"type":type_}
    doc["accessors"].append(acc);return len(doc["accessors"])-1
p=put([0,0,0,1,0,0,0,1,0],"VEC3")
doc["accessors"][p].update(min=[0,0,0],max=[1,1,0])
n=put([0,0,1]*3,"VEC3")
t=put([1,0,0,-1]*3,"VEC4")
ix=put([0,1,2],"SCALAR","H",5123)
dp=put([0,0,.5]*3,"VEC3")
doc["accessors"][dp].update(min=[0,0,.5],max=[0,0,.5])
dn=put([0,1,0]*3,"VEC3")
dt=put([0,.5,0]*3,"VEC3")
# Target 2 sparse position only: vertex 1 moves along +X.
si=view(struct.pack("<B",1));sv=view(struct.pack("<fff",2,0,0))
doc["accessors"].append({"componentType":5126,"count":3,"type":"VEC3",
    "min":[0,0,0],"max":[2,0,0],"sparse":{"count":1,"indices":{"bufferView":si,"componentType":5121},"values":{"bufferView":sv}}})
sparse=len(doc["accessors"])-1
times=put([0,2],"SCALAR")
doc["accessors"][times].update(min=[0],max=[2])
linear=put([0,0,1,.5],"SCALAR")
# two targets with cubic [in tangent, value, out tangent] per key, all tangents zero:
cubic=put([0,0,0,0,0,0, 0,0,1,.5,0,0],"SCALAR")
doc["meshes"]=[{"weights":[.2,.3],"extras":{"targetNames":["Smile","Blink"]},
               "primitives":[{"attributes":{"POSITION":p,"NORMAL":n,"TANGENT":t},"indices":ix,
                              "targets":[{"POSITION":dp,"NORMAL":dn,"TANGENT":dt},{"POSITION":sparse}]}]}]
doc["nodes"]=[{"mesh":0,"translation":[2,0,0]}, {"mesh":0,"translation":[-2,0,0],"weights":[.5,-.25]}]
doc["scene"]=0;doc["scenes"]=[{"nodes":[0,1]}]
def clip(name,sample,interpolation):
    return {"name":name,"samplers":[{"input":times,"output":sample,"interpolation":interpolation}],
            "channels":[{"sampler":0,"target":{"node":0,"path":"weights"}}]}
doc["animations"]=[clip("Linear",linear,"LINEAR"),clip("Step",linear,"STEP"),clip("Cubic",cubic,"CUBICSPLINE")]
doc["buffers"]=[{"byteLength":len(data),"uri":"data:application/octet-stream;base64,"+base64.b64encode(data).decode()}]
def write(name,d):
    (out/name).write_text(json.dumps(d,separators=(",",":"))+"\n",encoding="utf-8")
write("face.gltf",doc)
static=copy.deepcopy(doc);del static["animations"];write("face_static.gltf",static)
d=copy.deepcopy(doc);d["nodes"][1]["weights"]=[.1];write("bad_defaults.gltf",d)
d=copy.deepcopy(doc);d["animations"][0]["samplers"][0]["output"]=times;write("bad_weight_count.gltf",d)
d=copy.deepcopy(doc);d["meshes"][0]["primitives"][0]["targets"][0]["NORMAL"]=times;write("bad_delta_count.gltf",d)
d=copy.deepcopy(doc);d["meshes"][0]["primitives"][0]["targets"][0]["TEXCOORD_0"]=dp;write("bad_semantic.gltf",d)
d=copy.deepcopy(doc);d["meshes"][0]["primitives"].append(copy.deepcopy(d["meshes"][0]["primitives"][0]));d["meshes"][0]["primitives"][1]["targets"].pop();write("bad_target_counts.gltf",d)
d=copy.deepcopy(doc);d["animations"][0]["channels"].append(copy.deepcopy(d["animations"][0]["channels"][0]));write("duplicate_weight_channel.gltf",d)
