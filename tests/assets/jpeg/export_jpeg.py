import bpy,pathlib,sys
argv=sys.argv[sys.argv.index('--')+1:]
out=pathlib.Path(argv[0]);out.mkdir(parents=True,exist_ok=True)
bpy.ops.object.select_all(action='SELECT');bpy.ops.object.delete(use_global=False)
bpy.ops.mesh.primitive_plane_add(size=2)
o=bpy.context.object; o.name='JPEGPanel'
m=bpy.data.materials.new('JPEG surface');m.use_nodes=True;o.data.materials.append(m)
image=bpy.data.images.load(argv[1]);t=m.node_tree.nodes.new('ShaderNodeTexImage'); t.image=image
m.node_tree.links.new(t.outputs['Color'],m.node_tree.nodes.get('Principled BSDF').inputs['Base Color'])
bpy.ops.export_scene.fbx(filepath=str(out/'textured.fbx'),path_mode='COPY',embed_textures=True,use_selection=True,bake_anim=False,object_types={'MESH'})
# Neutralize absolute fixture paths without changing binary FBX offsets.
file=out/'textured.fbx'; data=file.read_bytes()
for parent in (out.resolve(),pathlib.Path(argv[1]).resolve().parent):
    prefix=str(parent).encode()
    label=b'C:\\BlenderFixture\\'
    if len(prefix)<len(label):
        label=b'X'*len(prefix)
    replacement=label+b'x'*(len(prefix)-len(label))
    data=data.replace(prefix,replacement)
    assert prefix not in data
file.write_bytes(data)
