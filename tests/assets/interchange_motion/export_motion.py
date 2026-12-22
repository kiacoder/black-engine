import bpy,pathlib,sys,math
out=pathlib.Path(sys.argv[sys.argv.index('--')+1]);out.mkdir(parents=True,exist_ok=True)
bpy.ops.object.select_all(action='SELECT');bpy.ops.object.delete(use_global=False)
scene=bpy.context.scene;scene.render.fps=24;scene.frame_start=1;scene.frame_end=25
parent=bpy.data.objects.new("MovingRoot",None);bpy.context.collection.objects.link(parent);parent.select_set(True)
bpy.ops.mesh.primitive_cube_add(size=1)
child=bpy.context.object;child.name="ChildPanel";child.parent=parent;child.location=(1,3,0)
parent.select_set(True)
for frame,x in [(1,0),(25,2)]:
    parent.location=(x,0,0);parent.keyframe_insert(data_path="location",frame=frame)
    child.rotation_euler.z=(frame-1)/24*math.pi/2;child.keyframe_insert(data_path="rotation_euler",frame=frame)
scene.frame_set(1)
bpy.ops.export_scene.fbx(filepath=str(out/"animated_nodes.fbx"),use_selection=True,object_types={'EMPTY','MESH'},bake_anim=True,bake_anim_use_all_actions=False,bake_anim_use_nla_strips=False,bake_anim_step=1.0,bake_anim_simplify_factor=0.0)
print("motion fixture", (out/"animated_nodes.fbx").stat().st_size)
