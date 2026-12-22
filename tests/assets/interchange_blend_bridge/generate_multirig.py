"""Original two independent rigs fixture derived from authored sleeve."""
import bpy,sys,math
from pathlib import Path
out=Path(sys.argv[sys.argv.index("--")+1])
bpy.ops.wm.open_mainfile(filepath=str(out/"sleeve.blend"),load_ui=False,use_scripts=False)
scene=bpy.context.scene
rig=bpy.data.objects["SleeveRig"];obj=bpy.data.objects["Sleeve"]
rig2=rig.copy();rig2.data=rig.data.copy();rig2.animation_data_clear();rig2.name="SecondRig"
scene.collection.objects.link(rig2);rig2.location=(2.0,.2,0)
obj2=obj.copy();obj2.data=obj.data.copy();obj2.name="SecondSleeve";scene.collection.objects.link(obj2)
obj2.parent=rig2;obj2.modifiers[0].object=rig2
bone=rig2.pose.bones["Lower"];bone.rotation_mode="XYZ"
for frame,angle in [(1,0),(25,-math.pi/3)]:
    bone.rotation_euler=(0,0,angle);bone.keyframe_insert(data_path="rotation_euler",frame=frame)
with (out/"multirig_reference.txt").open("w",encoding="utf-8",newline="\n") as f:
    for frame in [1,13,25]:
        scene.frame_set(frame)
        points=[]
        for item in (obj,obj2):
            ev=item.evaluated_get(bpy.context.evaluated_depsgraph_get());em=ev.to_mesh()
            for v in em.vertices:
                q=ev.matrix_world @ v.co;points.append((q.x,q.z,-q.y))
            ev.to_mesh_clear()
        f.write(f"{frame} {len(points)}\n")
        for q in points: f.write("%.9g %.9g %.9g\n" %q)
scene.frame_set(1)
bpy.ops.wm.save_as_mainfile(filepath=str(out/"multirig.blend"),compress=False)
bpy.ops.export_scene.gltf(filepath=str(out/"multirig.glb"),export_format="GLB",
    export_animations=True,export_skins=True,export_frame_range=True,export_force_sampling=True,
    export_animation_mode="SCENE",export_anim_scene_split_object=False,export_anim_slide_to_zero=True,
    export_influence_nb=8,export_all_influences=False,export_apply=False,export_yup=True,
    export_cameras=False,export_lights=False,export_extras=False,export_attributes=False,
    export_meshopt_compression_enable=False,export_draco_mesh_compression_enable=False,
    export_optimize_animation_size=False)
