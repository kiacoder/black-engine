import bpy, pathlib, sys, math
out=pathlib.Path(sys.argv[sys.argv.index('--')+1]); out.mkdir(parents=True,exist_ok=True)
bpy.ops.object.select_all(action='SELECT'); bpy.ops.object.delete(use_global=False)
def mat(name,rgb):
    m=bpy.data.materials.new(name); m.diffuse_color=(*rgb,1); m.use_nodes=True
    p=m.node_tree.nodes.get('Principled BSDF'); p.inputs['Base Color'].default_value=(*rgb,1)
    p.inputs['Roughness'].default_value=.65; p.inputs['Metallic'].default_value=.1
    return m
def mesh(name,verts,faces,materials,indices):
    m=bpy.data.meshes.new(name); m.from_pydata(verts,[],faces); m.update()
    o=bpy.data.objects.new(name,m); bpy.context.collection.objects.link(o); o.select_set(True)
    for ma in materials: m.materials.append(ma)
    for face,mid in zip(m.polygons,indices): face.material_index=mid
    uv=m.uv_layers.new(name="UVMap")
    for loop in m.loops:
        co=m.vertices[loop.vertex_index].co; uv.data[loop.index].uv=(co.x/2,co.y)
    return o
a=mat("Slate",(0.2,0.3,0.4)); b=mat("Indigo",(0.1,0.2,0.8)); c=mat("Steel",(0.65,0.7,0.75))
o1=mesh("TwoMaterialPanel",[(0,0,0),(2,0,0),(2,1,0),(0,1,0)],[(0,1,2),(0,2,3)],[a,b],[0,1])
o2=mesh("OffsetPanel",[(0,0,0),(1,0,0),(1,1,0),(0,1,0)],[(0,1,2),(0,2,3)],[c],[0,0])
o2.location=(4,2,0); o2.rotation_euler.z=math.pi/2; o2.scale=(2,.5,1)
bpy.context.view_layer.objects.active=o1
bpy.ops.export_scene.gltf(filepath=str(out/'panels.glb'), export_format='GLB', use_selection=True)
bpy.ops.export_scene.gltf(filepath=str(out/'panels.gltf'), export_format='GLTF_SEPARATE', use_selection=True)
bpy.ops.wm.obj_export(filepath=str(out/'panels.obj'), export_selected_objects=True, export_materials=True, export_triangulated_mesh=True)
bpy.ops.export_scene.fbx(filepath=str(out/'panels.fbx'), use_selection=True, bake_anim=False, add_leaf_bones=False, object_types={'MESH'})
print("EXPORTS",[(x.name,x.stat().st_size) for x in out.iterdir()])
