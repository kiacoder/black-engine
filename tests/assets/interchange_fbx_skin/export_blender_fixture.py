import bpy, pathlib, sys, math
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
modifier=ribbon.modifiers.new('Linear skin','ARMATURE'); modifier.object=rig
modifier.use_deform_preserve_volume=False
for f,angle,lower_angle in ((1,0,0),(7,0.4,-0.1),(13,0.85,-0.24)):
    scene.frame_set(f)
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
    f.write('# Blender 5.2.2 evaluated armature geometry, world positions mapped x,z,-y in metres\n')
    f.write('# frame source_vertex expected_x expected_y expected_z\n')
    for row in values: f.write('%d %d %.9f %.9f %.9f\n' % row)
def export(name):
    scene.frame_set(1)
    bpy.ops.export_scene.fbx(filepath=str(folder/name),use_selection=True,
        add_leaf_bones=False,object_types={'ARMATURE','MESH'},use_tspace=True,
        bake_anim=True,bake_anim_use_all_bones=True,bake_anim_use_nla_strips=False,
        bake_anim_use_all_actions=False,bake_anim_step=1.0,bake_anim_simplify_factor=0.0)
export('ribbon.fbx')
groups[0].remove([0])
export('unweighted.fbx')
for file in folder.glob('*.fbx'):
    data=file.read_bytes()
    assert b'kiacoder' not in data and str(folder).encode() not in data
