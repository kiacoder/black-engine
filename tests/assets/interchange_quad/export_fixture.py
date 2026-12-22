import bpy, pathlib, sys
out=pathlib.Path(sys.argv[sys.argv.index('--')+1]); out.mkdir(parents=True,exist_ok=True)
bpy.ops.object.select_all(action='SELECT'); bpy.ops.object.delete(use_global=False)
mesh=bpy.data.meshes.new("InterchangeQuad")
mesh.from_pydata([(0,0,0),(2,0,0),(2,1,0),(0,1,0)],[],[(0,1,2),(0,2,3)])
mesh.update()
obj=bpy.data.objects.new("InterchangeQuad",mesh); bpy.context.collection.objects.link(obj)
bpy.context.view_layer.objects.active=obj; obj.select_set(True)
uv=mesh.uv_layers.new(name="UVMap")
for loop in mesh.loops:
    co=mesh.vertices[loop.vertex_index].co; uv.data[loop.index].uv=(co.x/2,co.y)
mat=bpy.data.materials.new("Slate"); mat.diffuse_color=(0.2,0.3,0.4,1); mat.use_nodes=True
p=mat.node_tree.nodes.get('Principled BSDF'); p.inputs['Base Color'].default_value=(0.2,0.3,0.4,1); p.inputs['Roughness'].default_value=.65; p.inputs['Metallic'].default_value=.1
mesh.materials.append(mat)
bpy.ops.export_scene.gltf(filepath=str(out/'quad.glb'), export_format='GLB', use_selection=True)
bpy.ops.export_scene.gltf(filepath=str(out/'quad.gltf'), export_format='GLTF_SEPARATE', use_selection=True)
bpy.ops.wm.obj_export(filepath=str(out/'quad.obj'), export_selected_objects=True, export_materials=True, export_triangulated_mesh=True)
bpy.ops.export_scene.fbx(filepath=str(out/'quad.fbx'), use_selection=True, bake_anim=False, add_leaf_bones=False, object_types={'MESH'})
print("EXPORTS",[(x.name,x.stat().st_size) for x in out.iterdir()])
