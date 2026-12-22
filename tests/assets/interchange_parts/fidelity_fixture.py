import bpy, pathlib, sys, struct, zlib
root=pathlib.Path(sys.argv[sys.argv.index('--')+1]); root.mkdir(exist_ok=True)
bpy.ops.object.select_all(action='SELECT'); bpy.ops.object.delete(use_global=False)
def chunk(t,d):
    return struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d))
def image(name, rgba, space):
    path=root.joinpath(name+'.png')
    path.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',1,1,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(bytes([0,*rgba])))+chunk(b'IEND',b''))
    im=bpy.data.images.load(str(path)); im.colorspace_settings.name=space
    return im

bpy.ops.mesh.primitive_plane_add(size=2)
o=bpy.context.object; o.name='BasePanel'
colors=o.data.color_attributes.new(name='RGB',type='FLOAT_COLOR',domain='POINT')
for v in o.data.vertices:
    colors.data[v.index].color=(0.2 if v.co.x<0 else 0.6,0.3 if v.co.y<0 else 0.7,0.4,1)
m=bpy.data.materials.new('Fidelity material'); m.use_nodes=True; o.data.materials.append(m)
nodes=m.node_tree.nodes; links=m.node_tree.links
base=nodes.get('Principled BSDF')
def link(node, slot, name, rgba, color_space):
    tex=nodes.new('ShaderNodeTexImage'); tex.image=image(name,rgba,color_space)
    links.new(tex.outputs['Color'],node.inputs[slot])
link(base,'Base Color','base',(63,127,231,255),'sRGB')
link(base,'Emission Color','emissive',(252,42,19,255),'sRGB')
base.inputs['Emission Strength'].default_value=1
normal=nodes.new('ShaderNodeNormalMap')
link(normal,'Color','normal',(128,191,255,255),'Non-Color')
links.new(normal.outputs['Normal'],base.inputs['Normal'])
c=o.copy(); bpy.context.collection.objects.link(c); c.name='MirroredPanel'; c.location.x=5; c.scale.x=-2; c.scale.y=0.5; c.select_set(True)
def export(name, *, tangents):
    bpy.ops.export_scene.fbx(filepath=str(root/name), path_mode='COPY', embed_textures=True, use_selection=True, bake_anim=False, object_types={'MESH'}, use_tspace=tangents, colors_type='LINEAR')
export('fidelity.fbx',tangents=True)
export('normal_missing_tangents.fbx',tangents=False)
o.data.uv_layers.new(name='Extra UV')
export('extra_uv.fbx',tangents=True)
for f in root.glob('*.fbx'):
    data=f.read_bytes(); prefix=str(root).encode()
    label=b'C:\\BlenderFixture\\'; replacement=label+b'x'*(len(prefix)-len(label))
    assert len(replacement)==len(prefix)
    data=data.replace(prefix,replacement)
    assert prefix not in data
    f.write_bytes(data)
