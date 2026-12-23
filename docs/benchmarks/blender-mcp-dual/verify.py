import bpy,json,os
from pathlib import Path
from mathutils import Vector
s=bpy.context.scene
def xyz(v):return [round(float(x),6) for x in v]
def verify():
 o=bpy.data.objects["AnimatedProp"];positions={}
 for f in (1,24,48):
  s.frame_set(f);positions[str(f)]=xyz(o.location)
 panels=[bpy.data.objects["PanelMaster"]]+[bpy.data.objects[f"PanelInstance{i}"] for i in range(1,4)]
 return {"meshes":sum(o.type=="MESH" for o in s.objects),"vertices":sum(len(o.data.vertices) for o in s.objects if o.type=="MESH"),"materials":sorted(m.name for m in bpy.data.materials if m.users),"positions":positions,"instance_mesh_shared":all(p.data==panels[0].data for p in panels),"bevel":round(bpy.data.objects["Bench"].modifiers["EdgeBevel"].width,6),"camera":s.camera.name,"uv_layers":sum(len(o.data.uv_layers) for o in s.objects if o.type=="MESH")}
result=verify()
assert result["positions"]=={"1":[0,-1.2,.35],"24":[1.5,-1.2,.35],"48":[0,-1.2,.35]}
assert result["instance_mesh_shared"] and result["bevel"]==.035 and result["meshes"]==10
print("INDEPENDENT_VERIFICATION="+json.dumps(result,sort_keys=True))
