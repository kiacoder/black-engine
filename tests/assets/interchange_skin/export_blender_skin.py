# Original editable two-bone sleeve. Export and sample Blender's evaluated
# mesh positions for an independent CPU deformation oracle.
import bpy, math, pathlib, sys
out=pathlib.Path(sys.argv[sys.argv.index("--")+1])
bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete(use_global=False)
scene=bpy.context.scene
scene.render.fps=24
scene.frame_start=1
scene.frame_end=25
rigdata=bpy.data.armatures.new("SleeveRig")
rig=bpy.data.objects.new("SleeveRig",rigdata)
scene.collection.objects.link(rig)
bpy.context.view_layer.objects.active=rig
rig.select_set(True)
bpy.ops.object.mode_set(mode="EDIT")
base=rigdata.edit_bones.new("Upper")
base.head=(0,0,0);base.tail=(0,1,0)
lower=rigdata.edit_bones.new("Lower")
lower.head=(0,1,0);lower.tail=(0,2,0);lower.parent=base;lower.use_connect=True
bpy.ops.object.mode_set(mode="OBJECT")
vertices=[]
faces=[]
segments=12
rings=7
for i in range(rings):
    y=i/3
    for j in range(segments):
        theta=2*math.pi*j/segments
        vertices.append((.18*math.cos(theta),y,.18*math.sin(theta)))
for i in range(rings-1):
    for j in range(segments):
        k=(j+1)%segments
        faces.append((i*segments+j,i*segments+k,(i+1)*segments+k,(i+1)*segments+j))
mesh=bpy.data.meshes.new("SleeveMesh")
mesh.from_pydata(vertices,[],faces);mesh.update()
obj=bpy.data.objects.new("Sleeve",mesh)
scene.collection.objects.link(obj)
for f in mesh.polygons:f.use_smooth=True
upper=obj.vertex_groups.new(name="Upper")
lower_group=obj.vertex_groups.new(name="Lower")
for i,(_x,y,_z) in enumerate(vertices):
    w=min(1,max(0,(y-.66)/.68))
    if w<1:upper.add([i],1-w,"REPLACE")
    if w>0:lower_group.add([i],w,"REPLACE")
mod=obj.modifiers.new("Linear skin","ARMATURE")
mod.object=rig
mod.use_deform_preserve_volume=False
obj.parent=rig
bpy.context.view_layer.objects.active=rig
bone=rig.pose.bones["Lower"]
bone.rotation_mode="XYZ"
for frame,angle in [(1,0),(25,math.pi/2)]:
    bone.rotation_euler=(0,0,angle)
    bone.keyframe_insert(data_path="rotation_euler",frame=frame)
# Use endpoint and midpoint deformation from Blender evaluated geometry.
with (out/"blender_sleeve_reference.txt").open("w",encoding="utf-8",newline="\n") as f:
    for frame in [1,13,25]:
        scene.frame_set(frame)
        depsgraph=bpy.context.evaluated_depsgraph_get()
        evaluated=obj.evaluated_get(depsgraph)
        em=evaluated.to_mesh()
        f.write(f"{frame} {len(em.vertices)}\n")
        for vertex in em.vertices:
            v=evaluated.matrix_world @ vertex.co
            f.write(f"{v.x:.9g} {v.z:.9g} {-v.y:.9g}\n")
        evaluated.to_mesh_clear()
scene.frame_set(1)
bpy.ops.export_scene.gltf(filepath=str(out/"blender_sleeve.glb"),export_format="GLB",
    export_animations=True,export_force_sampling=True,export_animation_mode="SCENE",
    export_frame_range=True,export_skins=True)
