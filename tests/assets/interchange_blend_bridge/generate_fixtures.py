"""Original authored .blend fixtures and independent Blender world-space oracle."""
import bpy
import math
import json
from pathlib import Path
import sys
import struct
import zlib

out=Path(sys.argv[sys.argv.index("--")+1])
out.mkdir(parents=True,exist_ok=True)

def clear():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    bpy.data.orphans_purge(do_recursive=True)
    s=bpy.context.scene
    s.frame_start=1;s.frame_end=25;s.render.fps=24;s.render.fps_base=1
    s.unit_settings.scale_length=1
    return s

def mesh(name,verts,faces):
    m=bpy.data.meshes.new(name);m.from_pydata(verts,[],faces);m.update()
    o=bpy.data.objects.new(name,m);bpy.context.scene.collection.objects.link(o)
    return o

def material(name,color):
    m=bpy.data.materials.new(name);m.use_nodes=True
    p=next(n for n in m.node_tree.nodes if n.type=="BSDF_PRINCIPLED")
    p.inputs["Base Color"].default_value=(*color,1)
    p.inputs["Metallic"].default_value=.2
    p.inputs["Roughness"].default_value=.6
    return m

def png(path):
    def chunk(t,p):
        return struct.pack(">I",len(p))+t+p+struct.pack(">I",zlib.crc32(t+p))
    p=b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",2,2,8,2,0,0,0))
    p+=chunk(b"IDAT",zlib.compress(bytes([0,255,0,0,0,255,0,0,0,0,255,255,255,255])))
    path.write_bytes(p+chunk(b"IEND",b""))

scene=clear()
a=mesh("PanelA",[(0,0,0),(2,0,0),(2,1,0),(0,1,0)],[(0,1,2),(0,2,3)])
a.data.materials.append(material("Slate",(.2,.3,.4)))
a.data.materials.append(material("Steel",(.65,.7,.75)))
a.data.polygons[1].material_index=1
uv=a.data.uv_layers.new(name="UVMap")
for loop in a.data.loops:
    co=a.data.vertices[loop.vertex_index].co;uv.data[loop.index].uv=(co.x/2,co.y)
b=mesh("PanelB",[(0,0,0),(1,0,0),(1,1,0),(0,1,0)],[(0,1,2),(0,2,3)])
b.location=(4,2,0);b.rotation_euler.z=math.pi/2;b.scale=(2,.5,1)
b.data.materials.append(a.data.materials[1])
p=out/"pixels.png";png(p)
im=bpy.data.images.load(str(p));im.pack()
# Make packed image origin reproducible/relative; no sidecar in checked-in fixture.
im.filepath="//pixels.png"
tex=a.data.materials[0].node_tree.nodes.new("ShaderNodeTexImage");tex.image=im
shader=next(n for n in a.data.materials[0].node_tree.nodes if n.type=="BSDF_PRINCIPLED")
a.data.materials[0].node_tree.links.new(tex.outputs["Color"],shader.inputs["Base Color"])
bpy.ops.wm.save_as_mainfile(filepath=str(out/"panels.blend"),compress=False)
# Negative fixtures use only harmless unsupported data.
im.unpack(method="REMOVE");im.filepath=str(p)
bpy.ops.wm.save_as_mainfile(filepath=str(out/"unpacked.blend"),compress=False)
im.pack()
t=bpy.data.texts.new("UnexecutedNote");t.write("This is an inert test note.")
bpy.ops.wm.save_as_mainfile(filepath=str(out/"text.blend"),compress=False)
bpy.data.texts.remove(t)
a.data.materials[0].node_tree.nodes.new("ShaderNodeTexNoise")
bpy.ops.wm.save_as_mainfile(filepath=str(out/"procedural.blend"),compress=False)

scene=clear()
rigdata=bpy.data.armatures.new("SleeveRig")
rig=bpy.data.objects.new("SleeveRig",rigdata)
scene.collection.objects.link(rig)
bpy.context.view_layer.objects.active=rig;rig.select_set(True)
bpy.ops.object.mode_set(mode="EDIT")
base=rigdata.edit_bones.new("Upper");base.head=(0,0,0);base.tail=(0,1,0)
lower=rigdata.edit_bones.new("Lower");lower.head=(0,1,0);lower.tail=(0,2,0)
lower.parent=base;lower.use_connect=True
bpy.ops.object.mode_set(mode="OBJECT")
vertices=[];faces=[];segments=12;rings=7
for i in range(rings):
    y=i/3
    for j in range(segments):
        theta=2*math.pi*j/segments
        vertices.append((.18*math.cos(theta),y,.18*math.sin(theta)))
for i in range(rings-1):
    for j in range(segments):
        k=(j+1)%segments;faces.append((i*segments+j,i*segments+k,(i+1)*segments+k,(i+1)*segments+j))
obj=mesh("Sleeve",vertices,faces)
for f in obj.data.polygons:f.use_smooth=True
upper=obj.vertex_groups.new(name="Upper");lower_group=obj.vertex_groups.new(name="Lower")
for i,(_x,y,_z) in enumerate(vertices):
    w=min(1,max(0,(y-.66)/.68))
    if w<1: upper.add([i],1-w,"REPLACE")
    if w>0: lower_group.add([i],w,"REPLACE")
mod=obj.modifiers.new("Linear skin","ARMATURE");mod.object=rig;mod.use_deform_preserve_volume=False
obj.parent=rig
bone=rig.pose.bones["Lower"];bone.rotation_mode="XYZ"
for frame,angle in [(1,0),(25,math.pi/2)]:
    bone.rotation_euler=(0,0,angle);bone.keyframe_insert(data_path="rotation_euler",frame=frame)
with (out/"sleeve_reference.txt").open("w",encoding="utf-8",newline="\n") as f:
    for frame in [1,13,25]:
        scene.frame_set(frame)
        evaluated=obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
        em=evaluated.to_mesh()
        f.write(f"{frame} {len(em.vertices)}\n")
        for vertex in em.vertices:
            v=evaluated.matrix_world @ vertex.co
            f.write(f"{v.x:.9g} {v.z:.9g} {-v.y:.9g}\n")
        evaluated.to_mesh_clear()
scene.frame_set(1)
bpy.ops.wm.save_as_mainfile(filepath=str(out/"sleeve.blend"),compress=False)

# Independent mixed rigid + skinned, two skin parts under one animated rig.
extra=obj.copy();extra.data=obj.data.copy();extra.name="SleevePanel"
scene.collection.objects.link(extra);extra.location=(.55,0,0)
with (out/"multiskin_reference.txt").open("w",encoding="utf-8",newline="\n") as f:
    for frame in [1,13,25]:
        scene.frame_set(frame)
        points=[]
        for item in (obj,extra):
            ev=item.evaluated_get(bpy.context.evaluated_depsgraph_get());em=ev.to_mesh()
            for v in em.vertices:
                q=ev.matrix_world @ v.co;points.append((q.x,q.z,-q.y))
            ev.to_mesh_clear()
        f.write(f"{frame} {len(points)}\n")
        for q in points: f.write("%.9g %.9g %.9g\n" %q)
scene.frame_set(1)
bpy.ops.wm.save_as_mainfile(filepath=str(out/"multiskin.blend"),compress=False)

rigid=mesh("MovingTag",[(-.2,-.2,0),(.2,-.2,0),(.2,.2,0),(-.2,.2,0)],[(0,1,2),(0,2,3)])
for frame,loc in [(1,(1.8,0,0)),(25,(2.3,.5,0))]:
    rigid.location=loc;rigid.keyframe_insert(data_path="location",frame=frame)
with (out/"mixed_reference.txt").open("w",encoding="utf-8",newline="\n") as f:
    for frame in [1,13,25]:
        scene.frame_set(frame)
        points=[]
        for item in (obj,extra,rigid):
            ev=item.evaluated_get(bpy.context.evaluated_depsgraph_get());em=ev.to_mesh()
            for v in em.vertices:
                q=ev.matrix_world @ v.co;points.append((q.x,q.z,-q.y))
            ev.to_mesh_clear()
        f.write(f"{frame} {len(points)}\n")
        for q in points: f.write("%.9g %.9g %.9g\n" %q)
scene.frame_set(1)
bpy.ops.wm.save_as_mainfile(filepath=str(out/"mixed.blend"),compress=False)
# Unsupported non-transform animation must never disappear silently.
for frame,value in [(1,False),(25,True)]:
    rigid.hide_render=value;rigid.keyframe_insert(data_path="hide_render",frame=frame)
scene.frame_set(1)
bpy.ops.wm.save_as_mainfile(filepath=str(out/"mixed_visibility.blend"),compress=False)


# Canonical four-map packed PBR fixture; all maps separately authored.
scene=clear()
panel=mesh("PbrPanel",[(0,0,0),(2,0,0),(2,1,0),(0,1,0)],[(0,1,2),(0,2,3)])
panel.data.uv_layers.new(name="UVMap")
for loop in panel.data.loops:
    co=panel.data.vertices[loop.vertex_index].co;panel.data.uv_layers.active.data[loop.index].uv=(co.x/2,co.y)
mat=material("FullPackedPBR",(1,1,1));panel.data.materials.append(mat)
mat2=material("PaintedBack",(.2,.3,.4));panel.data.materials.append(mat2);panel.data.polygons[1].material_index=1
other=mesh("PbrInstance",[(0,0,0),(1,0,0),(1,1,0),(0,1,0)],[(0,1,2),(0,2,3)])
other.location=(3,0,0);other.data.materials.append(mat2)
tree=mat.node_tree;shader=next(n for n in tree.nodes if n.type=="BSDF_PRINCIPLED")
def map_node(name,rgb,space):
    path=out/(name+".png")
    def chunk(t,p): return struct.pack(">I",len(p))+t+p+struct.pack(">I",zlib.crc32(t+p))
    data=b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",2,2,8,2,0,0,0))
    data+=chunk(b"IDAT",zlib.compress(bytes([0,*rgb,*rgb,0,*rgb,*rgb])))
    path.write_bytes(data+chunk(b"IEND",b""))
    image=bpy.data.images.load(str(path));image.colorspace_settings.name=space;image.pack();image.filepath="//"+path.name
    n=tree.nodes.new("ShaderNodeTexImage");n.image=image;return n
base=map_node("pbr_base",(40,100,180),"sRGB")
mr=map_node("pbr_mr",(255,64,192),"Non-Color")
norm=map_node("pbr_normal",(128,128,255),"Non-Color")
emission=map_node("pbr_emissive",(10,200,30),"sRGB")
split=tree.nodes.new("ShaderNodeSeparateColor");split.mode="RGB"
normal=tree.nodes.new("ShaderNodeNormalMap");normal.space="TANGENT";normal.inputs["Strength"].default_value=.65
tree.links.new(base.outputs["Color"],shader.inputs["Base Color"])
tree.links.new(mr.outputs["Color"],split.inputs["Color"])
tree.links.new(split.outputs["Green"],shader.inputs["Roughness"])
tree.links.new(split.outputs["Blue"],shader.inputs["Metallic"])
tree.links.new(norm.outputs["Color"],normal.inputs["Color"])
tree.links.new(normal.outputs["Normal"],shader.inputs["Normal"])
shader.inputs["Emission Strength"].default_value=1
tree.links.new(emission.outputs["Color"],shader.inputs["Emission Color"])
bpy.ops.wm.save_as_mainfile(filepath=str(out/"pbr.blend"),compress=False)
bpy.ops.wm.save_as_mainfile(filepath=str(out/"pbr-compressed.blend"),compress=True)
# Same valid packed map but channels inverted: refuse semantic loss.
tree.links.new(split.outputs["Blue"],shader.inputs["Roughness"])
bpy.ops.wm.save_as_mainfile(filepath=str(out/"pbr_wrong_channel.blend"),compress=False)

# Actual compressed and linked-library fixtures. Paths are generated on demand.
bpy.ops.wm.save_as_mainfile(filepath=str(out/"compressed.blend"),compress=True)
scene=clear()
with bpy.data.libraries.load(str(out/"panels.blend"),link=True) as (src,dst):
    dst.objects=["PanelA"]
for linked in dst.objects:
    if linked: scene.collection.objects.link(linked)
bpy.ops.wm.save_as_mainfile(filepath=str(out/"linked.blend"),compress=False)

# Evaluated static mirror + fixed array + triangulate, independently measured
# before source is handed to the adapter. Asymmetric, two material subsets,
# nontrivial transform; mesh data is deliberately not applied in source.
bpy.ops.wm.open_mainfile(filepath=str(out/"panels.blend"),load_ui=False,use_scripts=False)
scene=bpy.context.scene
for item in list(scene.objects):bpy.data.objects.remove(item,do_unlink=True)
bpy.data.orphans_purge(do_recursive=True)
obj=mesh("EvaluatedPanel",[(.25,0,0),(1.2,0,.1),(1.4,.8,.2),(.35,1.1,.1),(.2,1.7,0)],
    [(0,1,2,3),(0,3,4)])
obj.location=(.2,.3,.4);obj.rotation_euler.z=.17;obj.scale=(1.1,.8,1)
a=material("PanelLow",(.2,.3,.4));a.node_tree.nodes.get("Principled BSDF").inputs["Metallic"].default_value=.31
b=material("PanelHigh",(.6,.4,.2));b.node_tree.nodes.get("Principled BSDF").inputs["Metallic"].default_value=.73
obj.data.materials.append(a);obj.data.materials.append(b);obj.data.polygons[1].material_index=1
mir=obj.modifiers.new("Mirror seam","MIRROR");mir.use_axis=(True,False,False);mir.use_mirror_merge=False
arr=obj.modifiers.new("Fixed row","ARRAY");arr.count=3;arr.use_relative_offset=False;arr.use_constant_offset=True;arr.constant_offset_displace=(0,2.1,0)
tri=obj.modifiers.new("Triangulate","TRIANGULATE")
bpy.context.view_layer.update()
ev=obj.evaluated_get(bpy.context.evaluated_depsgraph_get());em=ev.to_mesh();em.calc_loop_triangles()
expected={}
for face in em.loop_triangles:
    slot=ev.material_slots[face.material_index].material.name
    points=[]
    for i in face.vertices:
        q=ev.matrix_world@em.vertices[i].co;points.append((q.x,q.z,-q.y))
    expected.setdefault(slot,[]).append(points)
(out/"evaluated_reference.json").write_text(json.dumps(expected,indent=2,sort_keys=True)+"\n",encoding="utf-8")
ev.to_mesh_clear()
bpy.ops.wm.save_as_mainfile(filepath=str(out/"evaluated.blend"),compress=False)
arr.count=17
bpy.ops.wm.save_as_mainfile(filepath=str(out/"modifier-budget.blend"),compress=False)
arr.count=3;arr.fit_type="FIT_LENGTH"
bpy.ops.wm.save_as_mainfile(filepath=str(out/"modifier-dynamic-fit.blend"),compress=False)

# Actual 5.3 point-cloud object is outside this mesh bridge. Never let the
# exporter silently omit it. No Gaussian renderer/attribute claim.
if tuple(bpy.app.version)==(5,3,0):
    scene=clear()
    bpy.ops.object.pointcloud_random_add()
    assert bpy.context.object.type=="POINTCLOUD" and len(bpy.context.object.data.points)>0
    bpy.ops.wm.save_as_mainfile(filepath=str(out/"pointcloud53.blend"),compress=False)
