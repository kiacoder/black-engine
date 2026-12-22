import bpy, pathlib, sys, math, struct, zlib
from mathutils import Matrix, Vector
folder=pathlib.Path(sys.argv[sys.argv.index('--')+1]); folder.mkdir(exist_ok=True,parents=True)
bpy.ops.object.select_all(action='SELECT'); bpy.ops.object.delete(use_global=False)
scene=bpy.context.scene
scene.render.fps=24
scene.frame_start,scene.frame_end=1,13
arm=bpy.data.armatures.new('TwoBoneRig')
rig=bpy.data.objects.new('TestArmature',arm); bpy.context.collection.objects.link(rig)
bpy.context.view_layer.objects.active=rig; rig.select_set(True)
bpy.ops.object.mode_set(mode='EDIT')
lower=arm.edit_bones.new('Lower'); lower.head=(0,0,0); lower.tail=(0,1,0)
upper=arm.edit_bones.new('Upper'); upper.head=(0,1,0); upper.tail=(0,2,0)
upper.parent=lower; upper.use_connect=True
for i in range(4):
    b=arm.edit_bones.new('Aux'+str(i))
    b.head=(0,0,0);b.tail=(0,1,0);b.parent=lower
bpy.ops.object.mode_set(mode='OBJECT')
# Nontrivial common rig/mesh model transform exercises geometry_to_bone offset.
rig.location=(2.0,-0.5,0.75); rig.rotation_euler.z=0.25
bpy.context.view_layer.update()
points=[(-.3,0,0),(.3,0,0),(-.3,1,0),(.3,1,0),(-.3,2,0),(.3,2,0)]
geometry=bpy.data.meshes.new('RibbonGeometry')
geometry.from_pydata(points,[],[(0,1,3,2),(2,3,5,4)]); geometry.update()
uvs=geometry.uv_layers.new(name='UVMap')
for corner in geometry.loops:
    x,y,_=points[corner.vertex_index]
    uvs.data[corner.index].uv=((x+.3)/.6,y/2)
ribbon=bpy.data.objects.new('TestRibbon',geometry); bpy.context.collection.objects.link(ribbon)
ribbon.parent=rig; ribbon.location=(0.17,0.0,0.0)
ribbon.select_set(True)
groups=[ribbon.vertex_groups.new(name=n) for n in ('Lower','Upper')]
groups[0].add([0,1],1,'REPLACE')
groups[0].add([2,3],.65,'REPLACE')
groups[1].add([2,3],.35,'REPLACE')
groups[1].add([4,5],1,'REPLACE')
groups[0].add([2,3],.3,'REPLACE')
groups[1].add([2,3],.2,'REPLACE')
for i,w in enumerate((.17,.13,.11,.09)):
    ribbon.vertex_groups.new(name='Aux'+str(i)).add([2,3],w,'REPLACE')
ribbon.shape_key_add(name='Basis')
smile=ribbon.shape_key_add(name='Spread')
lift=ribbon.shape_key_add(name='Lift')
smile.data[2].co.x-=.1
smile.data[3].co.x+=.1
lift.data[4].co.y+=.15
lift.data[5].co.y+=.15
def chunk(t,d):
    return struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d))
def image(name,rgba,space):
    path=folder/(name+'.png')
    path.write_bytes(bytes.fromhex('89504e470d0a1a0a')+chunk(b'IHDR',struct.pack('>IIBBBBB',1,1,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(bytes([0,*rgba])))+chunk(b'IEND',b''))
    im=bpy.data.images.load(str(path));im.colorspace_settings.name=space
    return im
m=bpy.data.materials.new('RigTextured');m.use_nodes=True;ribbon.data.materials.append(m)
nodes=m.node_tree.nodes;links=m.node_tree.links
bsdf=nodes.get('Principled BSDF')
def link(node,slot,name,rgba,color_space):
    tex=nodes.new('ShaderNodeTexImage');tex.image=image(name,rgba,color_space)
    links.new(tex.outputs['Color'],node.inputs[slot])
link(bsdf,'Base Color','base',(63,127,231,255),'sRGB')
link(bsdf,'Emission Color','emissive',(252,42,19,255),'sRGB')
bsdf.inputs['Emission Strength'].default_value=1
normal=nodes.new('ShaderNodeNormalMap')
link(normal,'Color','normal',(128,191,255,255),'Non-Color')
links.new(normal.outputs['Normal'],bsdf.inputs['Normal'])
modifier=ribbon.modifiers.new('Linear skin','ARMATURE'); modifier.object=rig
modifier.use_deform_preserve_volume=False
for f,angle,lower_angle in ((1,0,0),(7,0.4,-0.1),(13,0.85,-0.24)):
    scene.frame_set(f)
    smile.value={1:.2,7:.6,13:1}[f];smile.keyframe_insert('value',frame=f)
    lift.value={1:0,7:.8,13:.4}[f];lift.keyframe_insert('value',frame=f)
    for i in range(4):
        b=rig.pose.bones['Aux'+str(i)];b.rotation_mode='XYZ'
        b.rotation_euler.z=angle*(i+1)*.1
        b.keyframe_insert(data_path='rotation_euler',frame=f,group=b.name)
    for bone,theta in ((rig.pose.bones['Lower'],lower_angle),(rig.pose.bones['Upper'],angle)):
        bone.rotation_mode='XYZ'; bone.rotation_euler.z=theta
        bone.keyframe_insert(data_path='rotation_euler',frame=f,group=bone.name)
if rig.animation_data.action: rig.animation_data.action.name='RibbonBend'
values=[]
for frame in (1,7,13):
    scene.frame_set(frame)
    dr=bpy.context.evaluated_depsgraph_get()
    obj=ribbon.evaluated_get(dr); me=obj.to_mesh()
    for v in me.vertices:
        world=obj.matrix_world @ v.co
        values.append((frame,v.index,float(world.x),float(world.z),float(-world.y)))
    obj.to_mesh_clear()
with folder.joinpath('blender_reference.tsv').open('w',newline='\n') as f:
    f.write('# Blender 5.2.2 evaluated 6-bone LBS and two shape keys, world positions mapped x,z,-y in metres\n')
    f.write('# frame source_vertex expected_x expected_y expected_z\n')
    for row in values: f.write('%d %d %.9f %.9f %.9f\n' % row)
def export(name,embed,tangents):
    scene.frame_set(1)
    bpy.ops.export_scene.fbx(filepath=str(folder/name),use_selection=True,
        add_leaf_bones=False,object_types={'ARMATURE','MESH'},use_tspace=tangents,
        path_mode='COPY',embed_textures=embed,bake_anim=True,
        bake_anim_use_all_bones=True,bake_anim_use_nla_strips=False,
        bake_anim_use_all_actions=False,bake_anim_step=1.0,bake_anim_simplify_factor=0.0)
export('rig_embedded.fbx',True,True)
export('rig_external.fbx',False,True)
export('rig_bad_basis.fbx',True,False)
# Mixed animated scene: a separate rigid pendant attached to a moving bone.
pendant_mesh=bpy.data.meshes.new('PendantGeometry')
pendant_mesh.from_pydata([(-.2,0,0),(.2,0,0),(0,.3,0)],[],[(0,1,2)])
pendant_mesh.update()
pendant=bpy.data.objects.new('RigidPendant',pendant_mesh)
bpy.context.collection.objects.link(pendant)
pendant.parent=rig
pendant.parent_type='BONE'
pendant.parent_bone='Upper'
pendant.location=(.2,.1,.4)
pendant.rotation_euler.z=.4
pendant.scale=(-1.1,.9,1.3)
pendant.select_set(True)
mixed=[]
for frame in (1,7,13):
    scene.frame_set(frame)
    dr=bpy.context.evaluated_depsgraph_get()
    obj=pendant.evaluated_get(dr); me=obj.to_mesh()
    for v in me.vertices:
        world=obj.matrix_world @ v.co
        mixed.append((frame,v.index,float(world.x),float(world.z),float(-world.y)))
    obj.to_mesh_clear()
with folder.joinpath('blender_rigid_reference.tsv').open('w',newline=chr(10)) as f:
    f.write('# Blender 5.2.2 mixed rig and mirrored bone-parented rigid pendant world positions'+chr(10))
    for row in mixed:f.write('%d %d %.9f %.9f %.9f'%row+chr(10))
export('rig_mixed.fbx',True,True)
bpy.data.objects.remove(pendant,do_unlink=True)
# Standalone blendshape node, with its own non-identity object transform.
ribbon.modifiers.remove(modifier)
ribbon.parent=None
ribbon.location=(.8,-.4,.6)
ribbon.rotation_euler.z=.17
ribbon.scale=(1.2,.9,1.1)
rig.select_set(False);ribbon.select_set(True)
bpy.context.view_layer.objects.active=ribbon
standalone=[]
for frame in (1,7,13):
    scene.frame_set(frame)
    dr=bpy.context.evaluated_depsgraph_get()
    obj=ribbon.evaluated_get(dr); me=obj.to_mesh()
    for v in me.vertices:
        world=obj.matrix_world @ v.co
        standalone.append((frame,v.index,float(world.x),float(world.z),float(-world.y)))
    obj.to_mesh_clear()
with folder.joinpath('blender_morph_only_reference.tsv').open('w',newline=chr(10)) as f:
    f.write('# Blender 5.2.2 standalone shape key geometry, x,z,-y in metres'+chr(10))
    for row in standalone:f.write('%d %d %.9f %.9f %.9f'%row+chr(10))
export('morph_only.fbx',True,True)
# Replace only absolute source paths using length-preserving FBX string bytes.
for file in folder.glob('*.fbx'):
    data=file.read_bytes()
    prefix=str(folder).encode()
    label=b'C:\\BlenderFixture\\'
    if len(prefix)>=len(label):
        replacement=label+b'x'*(len(prefix)-len(label))
        data=data.replace(prefix,replacement)
    assert b'kiacoder' not in data and prefix not in data
    file.write_bytes(data)

# Length-preserving malformed external dependency for path traversal regression.
source=folder.joinpath('rig_external.fbx').read_bytes()
before=b'rig_external.fbm';after=b'..'+bytes([92])+b'denied_folder'
assert len(before)==len(after) and before in source
folder.joinpath('rig_bad_path.fbx').write_bytes(source.replace(before,after))
