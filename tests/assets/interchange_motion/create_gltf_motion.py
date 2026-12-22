# Original deterministic glTF node-motion regression asset; no external art.
from pathlib import Path
import copy
import json
import struct

root=Path(__file__).parent
blob=bytearray()
views=[]
accessors=[]
def stream(rows,typ):
    offset=len(blob)
    flat=[v for row in rows for v in row]
    blob.extend(struct.pack("<"+"f"*len(flat),*flat))
    views.append(dict(buffer=0,byteOffset=offset,byteLength=len(blob)-offset))
    accessors.append(dict(bufferView=len(views)-1,componentType=5126,count=len(rows),type=typ))
    if typ=="SCALAR":
        accessors[-1].update(min=[min(flat)],max=[max(flat)])
    return len(accessors)-1

t=stream([(0,),(2,)],"SCALAR")
late=stream([(1,),(2,)],"SCALAR")
translation=stream([(0,0,0),(4,0,0)],"VEC3")
rotation=stream([(0,0,0,1),(0,0,1,0)],"VEC4")
scale=stream([(1,1,1),(2,2,2)],"VEC3")
cubic=stream([(0,0,0),(1,0,0),(0,2,0),(0,0,0),(1,2,0),(0,0,0)],"VEC3")
shortest=stream([(0,0,0,1),(0,0,-0.707106781,-0.707106781)],"VEC4")
cubic_rotation=stream([(0,0,0,0),(0,0,0,1),(0,0,0,0),
                       (0,0,0,0),(0,0,1,0),(0,0,0,0)],"VEC4")
pos=stream([(0,0,0),(1,0,0),(0,1,0)],"VEC3")
accessors[pos].update(min=[0,0,0],max=[1,1,0])
def sampler(i,o,mode):
    return dict(input=i,output=o,interpolation=mode)
def channel(i,n,path):
    return dict(sampler=i,target=dict(node=n,path=path))
model=dict(asset=dict(version="2.0"),scene=0,scenes=[dict(nodes=[1,2])],
    nodes=[dict(name="Child",mesh=0,translation=[1,0,0]),dict(name="Parent",children=[0]),
           dict(name="Unaffected",matrix=[1,0,0,0,0,1,0,0,0,0,1,0,7,0,0,1])],
    meshes=[dict(primitives=[dict(attributes=dict(POSITION=pos))])],
    buffers=[dict(uri="motion.bin",byteLength=len(blob))],bufferViews=views,accessors=accessors,
    animations=[dict(name="All modes",
        samplers=[sampler(t,translation,"LINEAR"),sampler(t,rotation,"LINEAR"),
                  sampler(late,scale,"STEP"),sampler(t,cubic,"CUBICSPLINE")],
        channels=[channel(0,1,"translation"),channel(1,0,"rotation"),
                  channel(2,0,"scale"),channel(3,0,"translation")]),
    dict(name="Shortest arc",samplers=[sampler(t,shortest,"LINEAR")],channels=[channel(0,0,"rotation")]),
    dict(name="Cubic quaternion",samplers=[sampler(t,cubic_rotation,"CUBICSPLINE")],channels=[channel(0,0,"rotation")])])
def save(filename,doc):
    (root/filename).write_text(json.dumps(doc,indent=2)+"\n",encoding="utf-8")
(root/"motion.bin").write_bytes(blob)
save("motion.gltf",model)
g=copy.deepcopy(model)
g["buffers"][0].pop("uri")
j=json.dumps(g,separators=(",",":")).encode()
j+=b" "*(-len(j)%4)
b=bytes(blob)+b"\x00"*(-len(blob)%4)
(root/"motion.glb").write_bytes(struct.pack("<III",0x46546c67,2,28+len(j)+len(b))+
    struct.pack("<II",len(j),0x4e4f534a)+j+struct.pack("<II",len(b),0x004e4942)+b)
# Regression fixtures: each rejects independently and preserves loaded source.
bad=copy.deepcopy(model)
bad["nodes"][0]["children"]=[1]
save("motion_cycle.gltf",bad)
bad=copy.deepcopy(model)
bad["animations"][0]["channels"].append(channel(0,1,"translation"))
save("motion_duplicate.gltf",bad)
bad=copy.deepcopy(model)
bad["animations"][0]["channels"][0]["target"]["path"]="weights"
save("motion_weights.gltf",bad)
bad=copy.deepcopy(model)
bad["animations"][0]["samplers"][0]["output"]=rotation
save("motion_wrong_type.gltf",bad)
bad=copy.deepcopy(model)
bad["animations"][0]["channels"][0]["target"]["node"]=2
save("motion_matrix_target.gltf",bad)
bad=copy.deepcopy(model)
bad["animations"][0]["samplers"][0]["input"]=late
# Change time to descending via different external payload.
bad["buffers"][0]["uri"]="motion_bad_time.bin"
bad_blob=bytearray(blob)
struct.pack_into("<ff",bad_blob,views[late]["byteOffset"],2,1)
(root/"motion_bad_time.bin").write_bytes(bad_blob)
save("motion_bad_time.gltf",bad)
