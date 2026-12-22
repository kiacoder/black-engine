# Regenerate the original parent/child motion fixture using Blender.
import bpy, pathlib, sys, math
out=pathlib.Path(sys.argv[sys.argv.index("--")+1])
bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete(use_global=False)
scene=bpy.context.scene
scene.render.fps=24
scene.frame_start=1
scene.frame_end=25
parent=bpy.data.objects.new("MovingRoot",None)
bpy.context.collection.objects.link(parent)
bpy.ops.mesh.primitive_cube_add(size=1)
child=bpy.context.object
child.name="ChildPanel"
child.parent=parent
child.location=(1,3,0)
for frame,x in [(1,0),(25,2)]:
    parent.location=(x,0,0)
    parent.keyframe_insert(data_path="location",frame=frame)
    child.rotation_euler.z=(frame-1)/24*math.pi/2
    child.keyframe_insert(data_path="rotation_euler",frame=frame)
scene.frame_set(1)
bpy.ops.export_scene.gltf(filepath=str(out/"animated_nodes.glb"),export_format="GLB",
    export_animations=True,export_force_sampling=True,export_animation_mode="SCENE",
    export_frame_range=True)
