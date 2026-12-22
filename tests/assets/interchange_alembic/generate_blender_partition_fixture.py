# Original geometry fixture: a concave L-shaped polygon and detached quad.
import bpy, sys
bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete(use_global=False)
scene=bpy.context.scene
scene.render.fps=24
scene.frame_start=1
scene.frame_end=3
m=bpy.data.meshes.new("PartitionMesh")
m.from_pydata([(0,0,0),(2,0,0),(2,1,0),(1,1,0),(1,2,0),(0,2,0),
               (3,0,0),(4,0,0),(4,1,0),(3,1,0)], [], [(0,1,2,3,4,5),(6,7,8,9)])
m.update()
o=bpy.data.objects.new("PartitionFixture",m)
scene.collection.objects.link(o)
o.select_set(True)
bpy.context.view_layer.objects.active=o
for name in ("Stone","Metal"):
    m.materials.append(bpy.data.materials.new(name))
m.polygons[0].material_index=0
m.polygons[1].material_index=1
uv=m.uv_layers.new(name="UVMap")
for l in m.loops:
    p=m.vertices[l.vertex_index].co
    uv.data[l.index].uv=(p.x/4,p.y/2)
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
options=dict(filepath=dest,start=1,end=3,selected=True,flatten=False,uvs=True,normals=True,face_sets=True,
             vcolors=False,export_hair=False,export_particles=False,use_instancing=False,packuv=True,orcos=False,
             export_custom_properties=False,triangulate=False)
assert "face_sets" in props
assert bpy.ops.wm.alembic_export(**{k:v for k,v in options.items() if k in props})=={"FINISHED"}
