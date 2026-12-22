"""Original Blender-authored asymmetric textured quad and independent oracle."""
import bpy, json, math, sys, struct, zlib, hashlib
from pathlib import Path
out=Path(sys.argv[sys.argv.index("--")+1])
out.mkdir(parents=True,exist_ok=True)
bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete(use_global=False)
bpy.data.orphans_purge(do_recursive=True)
scene=bpy.context.scene
scene.unit_settings.system="METRIC";scene.unit_settings.scale_length=1
vertices=[(0.,0.,0.),(2.,0.,0.),(1.7,1.3,0.),(-.3,.8,0.)]
uvs=[(.1,.2),(.9,.15),(.8,.95),(.2,.8)]
mesh=bpy.data.meshes.new("AsymmetricPanelMesh")
mesh.from_pydata(vertices,[],[(0,1,2,3)]);mesh.update()
obj=bpy.data.objects.new("AsymmetricPanel",mesh)
scene.collection.objects.link(obj)
obj.location=(.25,-.4,.7)
obj.rotation_euler.z=.2
obj.scale=(1.1,.9,1.)
uv=mesh.uv_layers.new(name="UVMap")
for loop in mesh.loops:uv.data[loop.index].uv=uvs[loop.vertex_index]
# Distinct RGB corners, image order is top row then bottom row.
pixels=[[(245,26,10),(17,212,63)],[(29,75,231),(183,56,196)]]
def chunk(kind,payload):
    return struct.pack(">I",len(payload))+kind+payload+struct.pack(">I",zlib.crc32(kind+payload))
raw=b"".join(bytes([0])+bytes(x for rgb in row for x in rgb) for row in pixels)
png=b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",2,2,8,2,0,0,0))+chunk(b"IDAT",zlib.compress(raw))+chunk(b"IEND",b"")
imagepath=out/"asymmetric.png";imagepath.write_bytes(png)
image=bpy.data.images.load(str(imagepath));image.pack();image.filepath="//asymmetric.png"
mat=bpy.data.materials.new("AsymmetricPBR");mat.use_nodes=True
shader=next(n for n in mat.node_tree.nodes if n.type=="BSDF_PRINCIPLED")
shader.inputs["Metallic"].default_value=.31
shader.inputs["Roughness"].default_value=.67
tex=mat.node_tree.nodes.new("ShaderNodeTexImage");tex.image=image
tex.extension="REPEAT";tex.interpolation="Linear"
uvnode=mat.node_tree.nodes.new("ShaderNodeUVMap");uvnode.uv_map="UVMap"
mat.node_tree.links.new(uvnode.outputs["UV"],tex.inputs["Vector"])
mat.node_tree.links.new(tex.outputs["Color"],shader.inputs["Base Color"])
mesh.materials.append(mat)
bpy.context.view_layer.update()
# Preserve independent world-space oracle in engine coordinates.
data={"blender_version":list(bpy.app.version),"blender_build":bpy.app.build_hash.decode(),
      "color_pixels_top_left_rows":pixels,"image_rgba_bytes":16,"roughness":.67,"metallic":.31,
      "points":[],"source_png_sha256":hashlib.sha256(png).hexdigest()}
for idx,vertex in enumerate(mesh.vertices):
    p=obj.matrix_world @ vertex.co
    data["points"].append({"position_y_up_m":[p.x,p.z,-p.y],"uv_blender_bottom_left":list(uvs[idx]),
       "uv_glTF_top_left":[uvs[idx][0],1-uvs[idx][1]]})
(out/"oracle.json").write_text(json.dumps(data,indent=2,sort_keys=True)+"\n",encoding="utf-8")
bpy.ops.wm.save_as_mainfile(filepath=str(out/"source.blend"),compress=False)
opts=dict(export_animation=False,export_hair=False,export_uvmaps=True,rename_uvmaps=True,
    export_mesh_colors=False,export_normals=True,export_materials=True,export_subdivision="IGNORE",
    export_armatures=False,export_shapekeys=False,use_instancing=False,
    generate_preview_surface=True,generate_materialx_network=False,export_textures_mode="NEW",
    overwrite_textures=True,relative_paths=True,export_custom_properties=False,author_blender_name=False,
    convert_world_material=False,export_lights=False,export_cameras=False,export_curves=False,
    export_points=False,export_volumes=False,triangulate_meshes=False,convert_scene_units="METERS",
    usdz_downscale_size="KEEP")
for suffix in ("usda","usdc","usd","usdz"):
    folder=out/suffix;folder.mkdir(exist_ok=True)
    path=folder/("asymmetric."+suffix)
    result=bpy.ops.wm.usd_export(filepath=str(path),**opts)
    if result!={"FINISHED"}: raise RuntimeError("USD export failed "+suffix)
# No normalization or editing of Blender exporter output.

# Genuine Blender normal-map exporter lane to assess its exact authored USD
# decoding semantics. Deliberately distinct green values prove V correction.
normal_root=out/"normal";normal_root.mkdir(exist_ok=True)
normal_pixels=[[(128,150,240),(160,128,245)],[(120,80,240),(90,180,220)]]
raw=b"".join(bytes([0])+bytes(x for rgb in row for x in rgb) for row in normal_pixels)
normal_png=b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",2,2,8,2,0,0,0))+chunk(b"IDAT",zlib.compress(raw))+chunk(b"IEND",b"")
normal_path=normal_root/"normal.png";normal_path.write_bytes(normal_png)
im=bpy.data.images.load(str(normal_path));im.colorspace_settings.name="Non-Color";im.pack();im.filepath="//normal/normal.png"
normal_tex=mat.node_tree.nodes.new("ShaderNodeTexImage");normal_tex.image=im
normal_tex.extension="REPEAT";normal_tex.interpolation="Linear"
normal_node=mat.node_tree.nodes.new("ShaderNodeNormalMap")
normal_node.space="TANGENT";normal_node.inputs["Strength"].default_value=1
mat.node_tree.links.new(uvnode.outputs["UV"],normal_tex.inputs["Vector"])
mat.node_tree.links.new(normal_tex.outputs["Color"],normal_node.inputs["Color"])
mat.node_tree.links.new(normal_node.outputs["Normal"],shader.inputs["Normal"])
normal_oracle=dict(data)
normal_oracle["normal_pixels_top_left_rows"]=normal_pixels
normal_oracle["normal_glTF_pixels_top_left_rows"]=[[[r,255-g,b] for r,g,b in row] for row in normal_pixels]
normal_oracle["normal_png_sha256"]=hashlib.sha256(normal_png).hexdigest()
normal_oracle["image_rgba_bytes"]=32
(normal_root/"oracle.json").write_text(json.dumps(normal_oracle,indent=2,sort_keys=True)+"\n",encoding="utf-8")
bpy.ops.wm.save_as_mainfile(filepath=str(normal_root/"source-normal.blend"),compress=False)
for suffix in ("usda","usdz"):
    folder=normal_root/suffix;folder.mkdir(exist_ok=True)
    path=folder/("asymmetric."+suffix)
    result=bpy.ops.wm.usd_export(filepath=str(path),**opts)
    if result!={"FINISHED"}: raise RuntimeError("USD normal export failed "+suffix)
