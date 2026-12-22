"""Original authored .blend fixtures and independent Blender world-space oracle."""
import bpy
import math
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
