"""Independent DCC workload, not engine-generated geometry.

Khronos Box geometry by Cesium (2017), CC BY 4.0, used as an attributed derivative.
The repeated objects, grid panels, transforms and scene are original test authoring.
"""
import bpy
import hashlib
import json
import math
from pathlib import Path
import sys

args=sys.argv[sys.argv.index("--")+1:]
out=Path(args[0]);out.mkdir(exist_ok=False,parents=True)
public=Path(args[1]).resolve(strict=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.frame_start=1;scene.frame_end=1;scene.render.fps=24;scene.render.fps_base=1
scene.unit_settings.system="METRIC";scene.unit_settings.scale_length=1
bpy.ops.import_scene.gltf(filepath=str(public))
meshes=[o for o in scene.objects if o.type=="MESH"]
assert len(meshes)==1,len(meshes)
base=meshes[0]
template=base.data.copy()
template.transform(base.matrix_world)
template.materials.clear()
for obj in list(scene.objects):bpy.data.objects.remove(obj,do_unlink=True)

def mat(name,color):
    m=bpy.data.materials.new(name);m.use_nodes=True
    shader=next(n for n in m.node_tree.nodes if n.type=="BSDF_PRINCIPLED")
    shader.inputs["Base Color"].default_value=(*color,1)
    shader.inputs["Metallic"].default_value=.15
    shader.inputs["Roughness"].default_value=.55
    return m
metal=mat("SlateMetal",(.27,.34,.42))
panel=mat("CoolPanel",(.48,.54,.61))
for i in range(32):
    data=template.copy();data.materials.append(metal)
    obj=bpy.data.objects.new(f"Block_{i:02}",data);scene.collection.objects.link(obj)
    obj.location=(2.0*(i%8),2.5*(i//8),0.15*(i%3))
    obj.rotation_euler.z=(i%5)*math.pi/12
    obj.scale=(.7+.05*(i%5),.5+.1*(i%4),.8+.15*(i%7))
for i in range(4):
    n=64
    verts=[(x/8,y/8,.045*math.sin(x/6)*math.cos(y/7)) for y in range(n+1) for x in range(n+1)]
    faces=[]
    for y in range(n):
        for x in range(n):
            a=y*(n+1)+x;b=a+1;c=a+n+1;d=c+1
            faces += [(a,b,d),(a,d,c)]
    mesh=bpy.data.meshes.new(f"PanelMesh_{i}");mesh.from_pydata(verts,[],faces);mesh.update();mesh.materials.append(panel)
    obj=bpy.data.objects.new(f"Panel_{i}",mesh);scene.collection.objects.link(obj)
    obj.location=(18+(i%2)*10,(i//2)*10,.25*i)
    obj.rotation_euler.z=i*math.pi/18
    obj.scale=(.9+.1*i,1.,1.)
bpy.context.view_layer.update()
scene.frame_set(1)
refs=[]
for obj in sorted(scene.objects,key=lambda x:x.name):
    obj.data.calc_loop_triangles()
    pts=[obj.matrix_world@v.co for v in obj.data.vertices]
    yup=[(v.x,v.z,-v.y) for v in pts]
    refs.append({"name":obj.name,"triangles":len(obj.data.loop_triangles),
        "low":[min(v[k] for v in yup) for k in range(3)],
        "high":[max(v[k] for v in yup) for k in range(3)]})
assert len(refs)==36 and sum(r["triangles"] for r in refs)==33152
bpy.ops.wm.save_as_mainfile(filepath=str(out/"warehouse.blend"),compress=False)
opts=dict(export_animation=False,export_hair=False,export_uvmaps=True,rename_uvmaps=True,
    export_mesh_colors=False,export_normals=True,export_materials=False,export_subdivision="IGNORE",
    export_armatures=False,export_shapekeys=False,use_instancing=False,
    generate_preview_surface=True,generate_materialx_network=False,export_textures_mode="NEW",
    overwrite_textures=True,relative_paths=True,export_custom_properties=False,author_blender_name=False,
    convert_world_material=False,export_lights=False,export_cameras=False,export_curves=False,
    export_points=False,export_volumes=False,triangulate_meshes=True,convert_scene_units="METERS",
    usdz_downscale_size="KEEP")
for suffix in ("usda","usdc","usd","usdz"):
    assert bpy.ops.wm.usd_export(filepath=str(out/("warehouse."+suffix)),**opts)=={"FINISHED"}
bpy.ops.object.select_all(action="SELECT")
alembic=dict(filepath=str(out/"warehouse.abc"),start=1,end=1,xsamples=1,gsamples=1,selected=True,
    flatten=False,uvs=True,normals=True,face_sets=False,vcolors=False,export_hair=False,
    export_particles=False,use_instancing=False,packuv=True,orcos=False,
    export_custom_properties=False,triangulate=True,evaluation_mode="RENDER")
assert bpy.ops.wm.alembic_export(**alembic)=={"FINISHED"}
files={p.name:{"bytes":p.stat().st_size,"sha256":hashlib.sha256(p.read_bytes()).hexdigest()} for p in out.glob("warehouse.*")}
(out/"oracle.json").write_text(json.dumps({"blender":bpy.app.version_string,"source_box_sha256":hashlib.sha256(public.read_bytes()).hexdigest(),
    "source_box_license":"CC-BY-4.0 Cesium 2017", "parts":refs,"source_files":files},indent=2,sort_keys=True)+"\n",encoding="utf-8")
print("BATCH8_DCC_WORKLOAD",len(refs),sum(r["triangles"] for r in refs),files)
