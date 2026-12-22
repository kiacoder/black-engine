"""Original eleven-joint humanoid reference with a two-second walk cycle."""
import bpy, math, pathlib, sys
out=pathlib.Path(sys.argv[sys.argv.index("--")+1])
bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete(use_global=False)
scene=bpy.context.scene
scene.render.fps=24
scene.frame_start=1
scene.frame_end=49
arm=bpy.data.armatures.new("ReferenceWalkerRig")
rig=bpy.data.objects.new("ReferenceWalkerRig",arm)
scene.collection.objects.link(rig)
bpy.context.view_layer.objects.active=rig
rig.select_set(True)
bpy.ops.object.mode_set(mode="EDIT")
bones={}
def bone(name,head,tail,parent=None):
    b=arm.edit_bones.new(name);b.head=head;b.tail=tail
    if parent:b.parent=bones[parent]
    bones[name]=b
bone("Pelvis",(0,0,1.03),(0,0,1.17))
bone("Spine",(0,0,1.17),(0,0,1.58),"Pelvis")
bone("Head",(0,0,1.58),(0,0,1.94),"Spine")
for side,x in [("L",-1),("R",1)]:
    bone("UpperArm."+side,(.32*x,0,1.55),(.39*x,0,1.22),"Spine")
    bone("Forearm."+side,(.39*x,0,1.22),(.40*x,0,.93),"UpperArm."+side)
    bone("Thigh."+side,(.14*x,0,1.06),(.15*x,0,.56),"Pelvis")
    bone("Shin."+side,(.15*x,0,.56),(.15*x,0,.12),"Thigh."+side)
bpy.ops.object.mode_set(mode="OBJECT")
vertices=[];faces=[];weights=[]
def box(center,half,joint):
    offset=len(vertices)
    for sx,sy,sz in [(-1,-1,-1),(1,-1,-1),(1,1,-1),(-1,1,-1),(-1,-1,1),(1,-1,1),(1,1,1),(-1,1,1)]:
        vertices.append(tuple(c+h*s for c,h,s in zip(center,half,(sx,sy,sz))))
        weights.append({joint:1})
    for face in [(0,3,2,1),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)]:
        faces.append(tuple(offset+i for i in face))
def limb(coords,radii,upper,lower):
    start=len(vertices);segments=8
    for ring,(center,radius) in enumerate(zip(coords,radii)):
        w=[0,0,.15,.5,.85,1,1][ring]
        for j in range(segments):
            theta=2*math.pi*j/segments
            vertices.append((center[0]+radius*math.cos(theta),center[1]+radius*math.sin(theta),center[2]))
            weights.append({upper:1-w,lower:w})
    for i in range(len(coords)-1):
        for j in range(segments):
            k=(j+1)%segments
            faces.append((start+i*segments+j,start+(i+1)*segments+j,start+(i+1)*segments+k,start+i*segments+k))
    faces.append(tuple(start+j for j in range(segments)))
    faces.append(tuple(start+(len(coords)-1)*segments+j for j in reversed(range(segments))))
box((0,0,1.13),(.23,.135,.13),"Pelvis")
box((0,0,1.40),(.285,.155,.245),"Spine")
box((0,-.17,1.46),(.15,.024,.10),"Spine")
box((0,0,1.78),(.17,.14,.19),"Head")
box((0,-.148,1.82),(.15,.023,.048),"Head")
for side,x in [("L",-1),("R",1)]:
    box((.31*x,0,1.52),(.095,.12,.10),"UpperArm."+side)
    limb([(.32*x,0,1.53),(.35*x,0,1.40),(.38*x,0,1.28),(.39*x,0,1.22),
          (.40*x,0,1.16),(.40*x,0,1.03),(.40*x,0,.94)],
         [.083,.085,.075,.075,.07,.07,.062],"UpperArm."+side,"Forearm."+side)
    box((.40*x,0,.90),(.066,.065,.09),"Forearm."+side)
    limb([(.14*x,0,1.06),(.145*x,0,.85),(.15*x,0,.64),(.15*x,0,.56),
          (.15*x,0,.48),(.15*x,0,.28),(.15*x,0,.12)],
         [.105,.102,.087,.085,.078,.073,.065],"Thigh."+side,"Shin."+side)
    box((.15*x,-.05,.075),(.083,.16,.065),"Shin."+side)
mesh=bpy.data.meshes.new("ReferenceWalker")
mesh.from_pydata(vertices,[],faces);mesh.update()
obj=bpy.data.objects.new("ReferenceWalker",mesh)
scene.collection.objects.link(obj)
for poly in mesh.polygons:poly.use_smooth=False
groups={name:obj.vertex_groups.new(name=name) for name in arm.bones.keys()}
for i,items in enumerate(weights):
    for name,w in items.items():
        if w>0:groups[name].add([i],w,"REPLACE")
mod=obj.modifiers.new("Linear skin","ARMATURE")
mod.object=rig;mod.use_deform_preserve_volume=False
obj.parent=rig
for b in rig.pose.bones:b.rotation_mode="XYZ"
for frame in [1,13,25,37,49]:
    phase=(frame-1)/48*2*math.pi
    rig.pose.bones["Pelvis"].location=(0,0,.035*(1-math.cos(2*phase)))
    rig.pose.bones["Pelvis"].keyframe_insert("location",frame=frame)
    for side,sign in [("L",1),("R",-1)]:
        hip=.53*math.cos(phase)*sign
        armAngle=-.45*math.cos(phase)*sign
        knee=.65*max(0,math.sin(phase)*sign)
        for name,angle in [("Thigh."+side,hip),("Shin."+side,-knee),("UpperArm."+side,armAngle),("Forearm."+side,.12+.12*abs(math.sin(phase)))]:
            b=rig.pose.bones[name]
            b.rotation_euler=(angle,0,0);b.keyframe_insert("rotation_euler",frame=frame)
scene.frame_set(1)
bpy.ops.export_scene.gltf(filepath=str(out/"blender_walker.glb"),export_format="GLB",
    export_animations=True,export_force_sampling=True,export_animation_mode="SCENE",
    export_frame_range=True,export_skins=True)
# Independent source-space pose oracle, converted to glTF Y-up coordinates.
with (out/"blender_walker_reference.txt").open("w",encoding="utf-8",newline="\n") as f:
    for frame in [1,13,25,37,49]:
        scene.frame_set(frame)
        evaluated=obj.evaluated_get(bpy.context.evaluated_depsgraph_get());em=evaluated.to_mesh()
        f.write(f"{frame} {len(em.vertices)}\n")
        for vertex in em.vertices:
            v=evaluated.matrix_world @ vertex.co
            f.write(f"{v.x:.9g} {v.z:.9g} {-v.y:.9g}\n")
        evaluated.to_mesh_clear()
