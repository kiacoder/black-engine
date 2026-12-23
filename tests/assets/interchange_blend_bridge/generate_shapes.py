"""Original Blender-authored shape-key qualification fixtures, no third-party content."""
import bpy,sys,json
from pathlib import Path
out=Path(sys.argv[sys.argv.index("--")+1])
out.mkdir(parents=True,exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene;scene.frame_start=1;scene.frame_end=25;scene.render.fps=24
mesh=bpy.data.meshes.new("ClothPanel");mesh.from_pydata([(-1,0,0),(1,0,0),(1,0,1),(-1,0,1)],[],[(0,1,2),(0,2,3)]);mesh.update()
obj=bpy.data.objects.new("MorphPanel",mesh);scene.collection.objects.link(obj)
for name,metal in (("CopperlessSteel",.2),("PolishedSteel",.8)):
    mat=bpy.data.materials.new(name);mat.use_nodes=True
    next(n for n in mat.node_tree.nodes if n.type=="BSDF_PRINCIPLED").inputs["Metallic"].default_value=metal
    mesh.materials.append(mat)
mesh.polygons[1].material_index=1
obj.shape_key_add(name="Basis")
bend=obj.shape_key_add(name="Bend")
lift=obj.shape_key_add(name="Lift")
bend.data[2].co.y=.65;bend.data[3].co.y=.33
lift.data[2].co.z=1.4;lift.data[3].co.z=1.2
for block,vals in [(bend,(.2,.9,.4)),(lift,(.6,.1,.8))]:
    for frame,val in zip((1,13,25),vals):
        block.value=val;block.keyframe_insert("value",frame=frame)
a=mesh.shape_keys.animation_data
for curve in a.action.layers[0].strips[0].channelbag(a.action_slot).fcurves:
    for key in curve.keyframe_points:key.interpolation="LINEAR"
scene.frame_set(1)
bpy.ops.wm.save_as_mainfile(filepath=str(out/"shape.blend"),compress=False)
def reference(name):
    oracle={}
    for frame in (1,7,13,19,25):
        scene.frame_set(frame)
        eval_obj=obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
        evaluated=eval_obj.to_mesh();evaluated.calc_loop_triangles()
        oracle[str(frame)]=[[[p.x,p.z,-p.y] for i in tri.vertices for p in (eval_obj.matrix_world@evaluated.vertices[i].co,)] for tri in evaluated.loop_triangles]
        eval_obj.to_mesh_clear()
    (out/(name+"_reference.json")).write_text(json.dumps(oracle),encoding="utf-8")
reference("shape")
scene.frame_set(13)
keybag=a.action.layers[0].strips[0].channelbag(a.action_slot)
curve=next(c for c in keybag.fcurves if c.data_path==bend.path_from_id("value"))
curve.mute=True;bend.value=.35
bpy.context.view_layer.update()
eval_obj=obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
evaluated=eval_obj.to_mesh();evaluated.calc_loop_triangles()
edited=[[[p.x,p.z,-p.y] for i in tri.vertices for p in (eval_obj.matrix_world@evaluated.vertices[i].co,)] for tri in evaluated.loop_triangles]
eval_obj.to_mesh_clear()
(out/"shape_edit_reference.json").write_text(json.dumps(edited),encoding="utf-8")
curve.mute=False
scene.frame_set(1)
bpy.ops.wm.save_as_mainfile(filepath=str(out/"shape.blend"),compress=False)
# Rig + shape delta interaction on the same mesh (one real vertex-group armature).
arm=bpy.data.armatures.new("ShapeRigData");rig=bpy.data.objects.new("ShapeRig",arm);scene.collection.objects.link(rig)
bpy.context.view_layer.objects.active=rig;rig.select_set(True);bpy.ops.object.mode_set(mode="EDIT")
bone=arm.edit_bones.new("BendBone");bone.head=(0,0,0);bone.tail=(0,0,1)
bpy.ops.object.mode_set(mode="OBJECT")
group=obj.vertex_groups.new(name="BendBone");group.add(list(range(len(mesh.vertices))),1.,"REPLACE")
mod=obj.modifiers.new("LinearSkin","ARMATURE");mod.object=rig
pb=rig.pose.bones["BendBone"];pb.rotation_mode="XYZ"
for frame,angle in ((1,0.),(13,.3),(25,.6)):
    pb.rotation_euler.z=angle;pb.keyframe_insert("rotation_euler",frame=frame)
scene.frame_set(1)
bpy.ops.wm.save_as_mainfile(filepath=str(out/"shape-rig.blend"),compress=False)
reference("shape-rig")
# Restore original mesh-only graph for negatives.
obj.modifiers.clear();obj.vertex_groups.clear();bpy.data.objects.remove(rig,do_unlink=True)
scene.frame_set(1)
scene.frame_set(1)
bend.relative_key=lift
bpy.ops.wm.save_as_mainfile(filepath=str(out/"shape-relative-invalid.blend"),compress=False)
bend.relative_key=mesh.shape_keys.reference_key
bend.mute=True
bpy.ops.wm.save_as_mainfile(filepath=str(out/"shape-muted-invalid.blend"),compress=False)
bend.mute=False
for curve in a.action.layers[0].strips[0].channelbag(a.action_slot).fcurves:
    curve.keyframe_points[0].interpolation="BEZIER"
bpy.ops.wm.save_as_mainfile(filepath=str(out/"shape-curve-invalid.blend"),compress=False)
