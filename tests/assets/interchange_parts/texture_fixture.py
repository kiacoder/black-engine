import bpy, pathlib, sys, struct, zlib
root=pathlib.Path(sys.argv[sys.argv.index('--')+1]); root.mkdir(exist_ok=True)
bpy.ops.object.select_all(action='SELECT'); bpy.ops.object.delete(use_global=False)
def chunk(t,d):
    return struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d))
root.joinpath('pixels.png').write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',2,1,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(bytes([0,255,0,0,255,0,255,0,255])))+chunk(b'IEND',b''))
image=bpy.data.images.load(str(root/'pixels.png'))
bpy.ops.mesh.primitive_plane_add(size=2)
o=bpy.context.object
o.name='TexturedPanel'
m=bpy.data.materials.new('Sample PNG')
m.use_nodes=True
nodes=m.node_tree.nodes
t=nodes.new('ShaderNodeTexImage'); t.image=image
base=nodes.get('Principled BSDF')
m.node_tree.links.new(t.outputs['Color'],base.inputs['Base Color'])
o.data.materials.append(m)
for name,embed in [('texture_local.fbx',False),('texture_embedded.fbx',True)]:
    bpy.ops.export_scene.fbx(filepath=str(root/name), path_mode='COPY', embed_textures=embed, use_selection=True, bake_anim=False, object_types={'MESH'})
