"""Original animated face mask: smile/blink shape keys plus an animated head rig."""
import bpy, math, sys, pathlib
out=pathlib.Path(sys.argv[sys.argv.index("--")+1])
out.mkdir(parents=True,exist_ok=True)
bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete(use_global=False)
scene=bpy.context.scene
scene.render.fps=24
scene.frame_start=1
scene.frame_end=25
arm=bpy.data.armatures.new("FaceRig")
rig=bpy.data.objects.new("FaceRig",arm)
scene.collection.objects.link(rig)
bpy.context.view_layer.objects.active=rig
rig.select_set(True)
bpy.ops.object.mode_set(mode="EDIT")
head=arm.edit_bones.new("Head");head.head=(0,0,0);head.tail=(0,0,1)
bpy.ops.object.mode_set(mode="OBJECT")
# Smooth triangulated curved mask, with high density at lips and eyelids.
verts=[];faces=[]
rows=17;cols=17
for j in range(rows):
    z=(j/(rows-1)-.5)*.8
    for i in range(cols):
        x=(i/(cols-1)-.5)*.64
        y=-.12*(1-(x/.32)**2)*(1-(z/.4)**2)
        verts.append((x,y,z))
for j in range(rows-1):
    for i in range(cols-1):
        a=j*cols+i
        faces.extend([(a,a+1,a+cols+1),(a,a+cols+1,a+cols)])
mesh=bpy.data.meshes.new("FaceMask")
mesh.from_pydata(verts,[],faces);mesh.update()
obj=bpy.data.objects.new("FaceMask",mesh)
scene.collection.objects.link(obj)
for poly in mesh.polygons:poly.use_smooth=True
obj.shape_key_add(name="Basis")
smile=obj.shape_key_add(name="Smile")
blink=obj.shape_key_add(name="Blink")
for i,(x,y,z) in enumerate(verts):
    lip=math.exp(-((z+.16)/.06)**2)*math.exp(-(x/.19)**6)
    smile.data[i].co.z+=.08*(abs(x)/.2)**1.6*lip
    smile.data[i].co.y-=.03*lip
    eyelid=math.exp(-((z-.13)/.055)**2)*math.exp(-((abs(x)-.13)/.095)**4)
    blink.data[i].co.z-=.072*eyelid
group=obj.vertex_groups.new(name="Head")
group.add(list(range(len(verts))),1.0,"REPLACE")
mod=obj.modifiers.new("Linear skin","ARMATURE")
mod.object=rig;mod.use_deform_preserve_volume=False
obj.parent=rig
b=rig.pose.bones["Head"];b.rotation_mode="XYZ"
for frame,sw,bw,angle in [(1,.25,0,0),(7,.6,.75,.22),(13,1,1,.45),(19,.6,.4,.22),(25,.25,0,0)]:
    smile.value=sw;smile.keyframe_insert("value",frame=frame)
    blink.value=bw;blink.keyframe_insert("value",frame=frame)
    b.rotation_euler=(0,angle,0);b.keyframe_insert("rotation_euler",frame=frame)
scene.frame_set(1)
bpy.ops.export_scene.gltf(filepath=str(out/"blender_face.glb"),export_format="GLB",
    export_animations=True,export_force_sampling=True,export_animation_mode="SCENE",
    export_frame_range=True,export_skins=True,export_morph=True,export_morph_normal=True)
# Blender exports the object shape-key and armature action as two clips
# in SCENE mode. Add a third synchronized clip that references both
# existing samplers unchanged; no authored accessors or BIN bytes altered.
def combine_clips(path):
    import json, struct
    raw=path.read_bytes()
    magic,version,total,length,kind=struct.unpack_from("<IIIII",raw)
    assert magic==0x46546c67 and version==2 and kind==0x4e4f534a and total==len(raw)
    doc=json.loads(raw[20:20+length])
    assert len(doc["animations"])==2
    merged={"name":"FaceRigAndMask","channels":[],"samplers":[]}
    used=set()
    for clip in doc["animations"]:
        offset=len(merged["samplers"])
        merged["samplers"].extend(clip["samplers"])
        for ch in clip["channels"]:
            key=(ch["target"]["node"],ch["target"]["path"])
            assert key not in used
            used.add(key)
            merged["channels"].append(dict(ch,sampler=ch["sampler"]+offset))
    doc["animations"].append(merged)
    payload=json.dumps(doc,separators=(",",":"),ensure_ascii=True).encode("ascii")
    payload+=b" "*(-len(payload)%4)
    tail=raw[20+length:]
    path.write_bytes(struct.pack("<IIIII",magic,version,20+len(payload)+len(tail),
        len(payload),kind)+payload+tail)
combine_clips(out/"blender_face.glb")
with (out/"blender_face_reference.txt").open("w",encoding="utf-8",newline="\n") as f:
    for frame in [1,7,13,19,25]:
        scene.frame_set(frame)
        evaluated=obj.evaluated_get(bpy.context.evaluated_depsgraph_get());em=evaluated.to_mesh()
        f.write(f"{frame} {len(em.vertices)}\n")
        for vertex in em.vertices:
            v=evaluated.matrix_world @ vertex.co
            f.write(f"{v.x:.9g} {v.z:.9g} {-v.y:.9g}\n")
        evaluated.to_mesh_clear()
