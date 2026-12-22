# Original deterministic two-joint skin fixture. Generates GLB and glTF.
from pathlib import Path
import copy
import json
import struct
out=Path(__file__).parent
blob=bytearray()
views=[]
accessors=[]
def stream(rows,typ,component=5126,normalized=False,vertex=False):
    while len(blob)%4:blob.append(0)
    offset=len(blob)
    flat=[v for row in rows for v in row]
    fmt={5126:"f",5121:"B",5123:"H"}[component]
    blob.extend(struct.pack("<"+fmt*len(flat),*flat))
    view=dict(buffer=0,byteOffset=offset,byteLength=len(blob)-offset)
    if vertex:view["target"]=34962
    views.append(view)
    a=dict(bufferView=len(views)-1,componentType=component,count=len(rows),type=typ)
    if normalized:a["normalized"]=True
    accessors.append(a)
    return len(accessors)-1
position=stream([(0,0,0),(0,2,0),(1,2,0),(1,0,0)],"VEC3",vertex=True)
accessors[position].update(min=[0,0,0],max=[1,2,0])
normal=stream([(0,0,1)]*4,"VEC3",vertex=True)
tangent=stream([(1,0,0,1)]*4,"VEC4",vertex=True)
uv=stream([(0,0),(0,1),(1,1),(1,0)],"VEC2",vertex=True)
joints=stream([(0,0,0,0),(1,0,0,0),(0,1,0,0),(0,0,0,0)],"VEC4",5121,vertex=True)
weights=stream([(1,0,0,0),(1,0,0,0),(.5,.5,0,0),(1,0,0,0)],"VEC4",vertex=True)
indices=stream([(0,),(1,),(2,),(0,),(2,),(3,)],"SCALAR",5123)
bind=stream([(1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1),(1,0,0,0,0,1,0,0,0,0,1,0,0,-1,0,1)],"MAT4")
time=stream([(0,),(2,)],"SCALAR")
accessors[time].update(min=[0],max=[2])
rot=stream([(0,0,0,1),(0,0,.707106781,.707106781)],"VEC4")
trans=stream([(0,0,0),(2,0,0)],"VEC3")
# Secondary quantized variant tests exact normalized integer sums.
quant=stream([(255,0,0,0),(255,0,0,0),(128,127,0,0),(255,0,0,0)],"VEC4",5121,True,True)
joint16=stream([(0,0,0,0),(1,0,0,0),(0,1,0,0),(0,0,0,0)],"VEC4",5123,vertex=True)
bad=stream([(0,0,0,0)]*4,"VEC4",vertex=True)
badj=stream([(0,0,0,0),(2,0,0,0),(0,1,0,0),(0,0,0,0)],"VEC4",5121,vertex=True)
model=dict(asset=dict(version="2.0"),scene=0,scenes=[dict(nodes=[0,2])],
  nodes=[dict(name="RootJoint",children=[1]),dict(name="Elbow",translation=[0,1,0]),
         dict(name="Ribbon",mesh=0,skin=0,translation=[10,0,0])],
  meshes=[dict(primitives=[dict(attributes=dict(POSITION=position,NORMAL=normal,TANGENT=tangent,TEXCOORD_0=uv,JOINTS_0=joints,WEIGHTS_0=weights),indices=indices)])],
  skins=[dict(name="Elbow rig",joints=[0,1],skeleton=0,inverseBindMatrices=bind)],
  buffers=[dict(uri="ribbon.bin",byteLength=len(blob))],bufferViews=views,accessors=accessors,
  animations=[dict(name="Bend and translate",samplers=[dict(input=time,output=rot),dict(input=time,output=trans)],
      channels=[dict(sampler=0,target=dict(node=1,path="rotation")),dict(sampler=1,target=dict(node=0,path="translation"))])])
def save(filename,doc):
    (out/filename).write_text(json.dumps(doc,indent=2)+"\n",encoding="utf-8")
(out/"ribbon.bin").write_bytes(blob)
save("ribbon.gltf",model)
g=copy.deepcopy(model)
g["buffers"][0].pop("uri")
j=json.dumps(g,separators=(",",":")).encode()
j+=b" "*(-len(j)%4)
b=bytes(blob)+b"\x00"*(-len(blob)%4)
(out/"ribbon.glb").write_bytes(struct.pack("<III",0x46546c67,2,28+len(j)+len(b))+
    struct.pack("<II",len(j),0x4e4f534a)+j+struct.pack("<II",len(b),0x004e4942)+b)
def attrs(doc):return doc["meshes"][0]["primitives"][0]["attributes"]
q=copy.deepcopy(model)
attrs(q)["WEIGHTS_0"]=quant
attrs(q)["JOINTS_0"]=joint16
save("quantized.gltf",q)
q=copy.deepcopy(model);attrs(q)["WEIGHTS_0"]=bad;save("bad_weights.gltf",q)
q=copy.deepcopy(model);attrs(q)["JOINTS_0"]=badj;save("bad_joints.gltf",q)
q=copy.deepcopy(model);attrs(q)["WEIGHTS_1"]=weights;save("extra_influences.gltf",q)
q=copy.deepcopy(model);q["skins"][0]["joints"]=[0,0];save("duplicate_joints.gltf",q)
q=copy.deepcopy(model);q["skins"][0]["inverseBindMatrices"]=rot;save("bad_bind.gltf",q)
q=copy.deepcopy(model);q["skins"][0]["skeleton"]=2;save("bad_skeleton.gltf",q)
q=copy.deepcopy(model);q.pop("animations");save("rest_only.gltf",q)
q=copy.deepcopy(model);q["skins"][0].pop("inverseBindMatrices");save("identity_bind.gltf",q)
q=copy.deepcopy(model);q["scenes"][0]["nodes"]=[2];save("missing_joint_scene.gltf",q)
q=copy.deepcopy(model)
q["nodes"].append(dict(name="Another instance",mesh=0,skin=0,translation=[20,0,0]))
q["scenes"][0]["nodes"].append(3)
save("instances.gltf",q)

# Mixed character mesh/rigid-node regression: both static and actively animated
# rigid meshes reuse the ribbon coordinates but have no joint/weight semantics.
q=copy.deepcopy(model)
rigid=copy.deepcopy(q["meshes"][0])
for semantic in ("JOINTS_0","WEIGHTS_0"):
    rigid["primitives"][0]["attributes"].pop(semantic)
q["meshes"].append(rigid)
q["nodes"].extend([
    dict(name="MovingRigid",mesh=1,scale=[-1,2,1]),
    dict(name="StaticRigid",mesh=1,translation=[7,3,0]),
])
q["nodes"][0]["children"].append(3)
q["scenes"][0]["nodes"].append(4)
q["animations"][0]["channels"].append(dict(sampler=1,target=dict(node=3,path="translation")))
save("mixed_rigid.gltf",q)
q["meshes"][1]["primitives"][0]["mode"]=1
save("bad_mixed_rigid.gltf",q)

# Independent-armature profile: distinct two- and three-joint palettes with
# disjoint root trees, independently keyed translation/rotation, and meshes
# whose bind-world positions and material assignments are independently known.
joints_b=stream([(0,0,0,0),(1,0,0,0),(2,0,0,0),(0,2,0,0)],"VEC4",5121,vertex=True)
weights_b=stream([(1,0,0,0),(1,0,0,0),(1,0,0,0),(.5,.5,0,0)],"VEC4",vertex=True)
bind_b=stream([(1,0,0,0,0,1,0,0,0,0,1,0,0,-y,0,1) for y in (0,2,3)],"MAT4")
trans_b=stream([(10,0,0),(10,0,3)],"VEC3")
tip_b=stream([(0,1,0),(0,3,0)],"VEC3")
q=copy.deepcopy(model)
q["buffers"][0].update(uri="multi_armature.bin",byteLength=len(blob))
q["nodes"].extend([
    dict(name="OtherRoot",translation=[10,0,0],children=[4]),
    dict(name="OtherMiddle",translation=[0,2,0],children=[5]),
    dict(name="OtherTip",translation=[0,1,0]),
    dict(name="OtherRibbon",mesh=1,skin=1,translation=[200,0,0]),
])
q["scenes"][0]["nodes"].extend([3,6])
q["skins"].append(dict(name="Independent rig",skeleton=3,joints=[3,4,5],inverseBindMatrices=bind_b))
mesh_b=copy.deepcopy(q["meshes"][0])
mesh_b["primitives"][0]["attributes"].update(JOINTS_0=joints_b,WEIGHTS_0=weights_b)
q["meshes"].append(mesh_b)
q["materials"]=[
    dict(name="A",pbrMetallicRoughness=dict(baseColorFactor=[0.1,0.2,0.8,1])),
    dict(name="B",pbrMetallicRoughness=dict(baseColorFactor=[0.8,0.2,0.1,1])),
]
q["meshes"][0]["primitives"][0]["material"]=0
q["meshes"][1]["primitives"][0]["material"]=1
clip=q["animations"][0]
clip["samplers"].extend([dict(input=time,output=trans_b),dict(input=time,output=tip_b)])
clip["channels"].extend([
    dict(sampler=2,target=dict(node=3,path="translation")),
    dict(sampler=3,target=dict(node=5,path="translation")),
])
(out/"multi_armature.bin").write_bytes(blob)
save("multi_armature.gltf",q)
bad=copy.deepcopy(q);bad["nodes"][6]["skin"]=0;save("bad_multi_armature_palette.gltf",bad)
bad=copy.deepcopy(q);bad["scenes"][0]["nodes"].remove(3);save("bad_multi_armature_scene.gltf",bad)
bad=copy.deepcopy(q);bad["skins"][1]["skeleton"]=0;save("bad_multi_armature_skeleton.gltf",bad)
