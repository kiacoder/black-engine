import bpy, pathlib, sys
bpy.ops.object.select_all(action='SELECT')
bpy.ops.object.delete(use_global=False)
scene=bpy.context.scene
scene.render.fps=24
scene.frame_start=1
scene.frame_end=3
m=bpy.data.meshes.new("Mesh")
m.from_pydata([(0,0,0),(1,0,0),(1,1,0),(0,1,0)], [], [(0,1,2,3)])
m.update()
o=bpy.data.objects.new("Quad",m)
scene.collection.objects.link(o)
o.select_set(True)
bpy.context.view_layer.objects.active=o
uv=m.uv_layers.new(name="UVMap")
for l in m.loops:
    p=m.vertices[l.vertex_index].co
    uv.data[l.index].uv=(p.x,p.y)
o.shape_key_add(name="Basis")
key=o.shape_key_add(name="Raise")
for v in key.data:
    v.co.z+=1
for i in range(1,4):
    scene.frame_set(i)
    o.location.x=float(i)
    o.keyframe_insert(data_path="location",frame=i)
    key.value=(i-1)/2
    key.keyframe_insert(data_path="value",frame=i)
dest=sys.argv[sys.argv.index("--")+1]
props=set(bpy.ops.wm.alembic_export.get_rna_type().properties.keys())
options=dict(filepath=dest,start=1,end=3,selected=True,visible_objects_only=True,flatten=False,uvs=True, normals=True,face_sets=False,vcolors=False,export_hair=False,export_particles=False,use_instancing=False,packuv=True,orcos=False,export_custom_properties=False)
print("DCC EXPORT OPTIONS",sorted(props))
print(bpy.ops.wm.alembic_export(**{k:v for k,v in options.items() if k in props}))
