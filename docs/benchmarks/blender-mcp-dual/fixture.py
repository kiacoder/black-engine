import bpy, math, mathutils, json, os
from mathutils import Vector
from pathlib import Path
out=Path(os.environ["MCP_BENCH_OUTPUT"])
# Factory cube deliberately retained for initial discovery; replace it here.
for o in list(bpy.data.objects): bpy.data.objects.remove(o,do_unlink=True)
for c in list(bpy.data.collections): bpy.data.collections.remove(c)
scene=bpy.context.scene
coll=bpy.data.collections.new("ModularGallery");scene.collection.children.link(coll)
def mat(name,color,metal,rough):
 m=bpy.data.materials.new(name);m.diffuse_color=(*color,1);m.use_nodes=True;p=m.node_tree.nodes.get("Principled BSDF")
 p.inputs["Base Color"].default_value=(*color,1);p.inputs["Metallic"].default_value=metal;p.inputs["Roughness"].default_value=rough
 return m
wall=mat("LimestoneGray",(.55,.58,.62),0,.72);metal=mat("BrushedMetal",(.27,.34,.40),.8,.28);blue=mat("SlateBlue",(.12,.25,.36),.1,.46)
def cube(name,loc,dimensions,m):
 bpy.ops.mesh.primitive_cube_add(size=1,location=loc);o=bpy.context.object;o.name=name;o.dimensions=dimensions;bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
 for c in list(o.users_collection):c.objects.unlink(o)
 coll.objects.link(o);o.data.materials.append(m);return o
floor=cube("Floor",(0,0,-.15),(8,6,.3),wall)
back=cube("BackWall",(0,2.8,1.4),(8,.25,2.8),wall)
panel=cube("PanelMaster",(-2,2.6,1.4),(1.6,.15,2.2),metal)
for i in range(1,4):
 o=panel.copy();o.data=panel.data;coll.objects.link(o);o.name=f"PanelInstance{i}";o.location.x=-2+i*1.35
bench=cube("Bench",(0,.4,.5),(2,.65,.25),blue);b=bench.modifiers.new("EdgeBevel","BEVEL");b.width=.035;b.segments=3
for x in (-.8,.8):cube(f"BenchLeg{x}",(x,.4,.23),(.18,.5,.46),metal)
prop=cube("AnimatedProp",(0,-1.2,.35),(.55,.55,.7),blue);prop.keyframe_insert("location",frame=1);prop.location.x=1.5;prop.keyframe_insert("location",frame=24);prop.location.x=0;prop.keyframe_insert("location",frame=48)
scene.frame_set(24)
bpy.ops.object.camera_add(location=(9,-12,7));cam=bpy.context.object;cam.name="BenchmarkCamera";cam.rotation_euler=(Vector((0,.6,.85))-cam.location).to_track_quat("-Z","Y").to_euler();cam.data.type="ORTHO";cam.data.ortho_scale=10;scene.camera=cam
for name,loc,energy,size in [("Key",(0,-4,6),900,5),("Fill",(4,3,5),500,4)]:
 bpy.ops.object.light_add(type="AREA",location=loc);o=bpy.context.object;o.name=name;o.data.energy=energy;o.data.shape="DISK";o.data.size=size;o.rotation_euler=(Vector((0,0,1))-o.location).to_track_quat("-Z","Y").to_euler()
scene.render.engine="CYCLES";scene.cycles.device="CPU";scene.cycles.samples=8;scene.render.resolution_x=400;scene.render.resolution_y=300;scene.render.resolution_percentage=100
scene.render.image_settings.file_format="PNG";scene.render.filepath=str(out/"after.png")
scene.render.threads_mode="FIXED";scene.render.threads=3
bpy.ops.wm.save_as_mainfile(filepath=str(out/"fixture.blend"))
bpy.ops.export_scene.gltf(filepath=str(out/"fixture.glb"),export_format="GLB")
bpy.ops.render.render(write_still=True)
result={"name":"gallery","frame":scene.frame_current,"meshes":sum(o.type=="MESH" for o in scene.objects)}
print(json.dumps(result))
