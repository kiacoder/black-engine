import bpy, pathlib, sys
root=pathlib.Path(sys.argv[sys.argv.index('--')+1])
bpy.ops.object.select_all(action='SELECT'); bpy.ops.object.delete(use_global=False)
bpy.ops.mesh.primitive_plane_add(size=2)
o=bpy.context.object; o.name='BasePanel'
m=o.copy()
bpy.context.collection.objects.link(m)
m.name='MirroredPanel'; m.location.x=5; m.scale.x=-1; m.select_set(True)
bpy.ops.export_scene.fbx(filepath=str(root/'mirrored_instances.fbx'),use_selection=True,bake_anim=False,object_types={'MESH'})
