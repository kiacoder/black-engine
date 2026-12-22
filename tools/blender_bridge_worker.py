"""Run only as trusted repository worker under Blender's disabled-autoexec CLI."""
import bpy
import json
import math
from pathlib import Path
import sys
import struct
import os

HOST_52=((5,2,2),b"d13f752e3b9c")
HOST_53=((5,3,0),b"02f0899d78e3")
SOURCE_PROFILES={b"BLENDER17-01v0502":((5,2,45),{HOST_52,HOST_53}),
                 b"BLENDER17-01v0503":((5,3,31),{HOST_53})}

MAX_VERTICES = 100000
MAX_LOOPS = 300000
MAX_PACKED = 32 * 1024 * 1024

def require(test, reason):
    if not test:
        raise RuntimeError("BLACK_BLEND_REJECT: " + reason)

def finite(x):
    try:
        return all(math.isfinite(float(v)) for v in x)
    except TypeError:
        return math.isfinite(float(x))

def no_drivers(id_):
    data = getattr(id_, "animation_data", None)
    if data:
        require(not data.drivers, "Driver expressions are unsupported: " + id_.name)
        require(not data.nla_tracks, "NLA tracks are unsupported in scene-sampled profile: " + id_.name)
    return bool(data and data.action)

def verify_object_animation(o,scene):
    data=o.animation_data
    if not data or not data.action:return False
    action=data.action
    require(data.action_slot and len(action.layers)==1 and len(action.layers[0].strips)==1,
        "Only one action layer/strip and explicit slot are qualified: "+o.name)
    strip=action.layers[0].strips[0]
    require(strip.type=="KEYFRAME","Unsupported action strip")
    bag=strip.channelbag(data.action_slot)
    require(bag and bag.fcurves,"Action lacks active channel bag")
    tr={"location":3,"rotation_euler":3,"rotation_quaternion":4,"scale":3}
    paths=dict(tr)
    if o.type=="ARMATURE":
        for bone in o.pose.bones:
            for prop,length in tr.items():paths[bone.path_from_id(prop)]=length
    seen=set()
    for curve in bag.fcurves:
        pair=(curve.data_path,curve.array_index)
        require(curve.data_path in paths and 0<=curve.array_index<paths[curve.data_path] and pair not in seen,
            "Unsupported/duplicate animation channel: "+curve.data_path)
        seen.add(pair)
        require(not curve.modifiers and not curve.mute and curve.is_valid and len(curve.keyframe_points)<=301,
            "Unsupported F-curve modifiers/mute or key budget")
        for key in curve.keyframe_points:
            require(finite(key.co) and finite(key.handle_left) and finite(key.handle_right) and
                scene.frame_start<=key.co.x<=scene.frame_end,"Key outside finite scene sampling range")
    return True

def tuple_value(socket):
    value = socket.default_value
    try:
        return tuple(value)
    except TypeError:
        return value

def packed_dimensions(data):
    # Inspect only encoded metadata; never trigger Blender image decoding to
    # discover dimensions. The native decoder is still the validity authority.
    if data.startswith(b"\x89PNG\r\n\x1a\n"):
        require(len(data)>=33 and data[8:16]==b"\0\0\0\rIHDR","Invalid PNG IHDR")
        w,h=struct.unpack_from(">II",data,16)
    elif data.startswith(b"\xff\xd8"):
        pos=2;w=h=0
        while pos<len(data):
            require(data[pos]==0xff,"Invalid JPEG marker")
            while pos<len(data) and data[pos]==0xff: pos+=1
            require(pos<len(data),"Truncated JPEG marker")
            marker=data[pos];pos+=1
            require(marker not in {0xd9,0xda},"JPEG missing size before scan")
            require(pos+2<=len(data),"Truncated JPEG segment")
            size=int.from_bytes(data[pos:pos+2],"big")
            require(size>=2 and pos+size<=len(data),"Invalid JPEG segment length")
            if marker in {0xc0,0xc1,0xc2}:
                require(size>=8,"Truncated JPEG frame")
                h,w=struct.unpack_from(">HH",data,pos+3)
                break
            pos+=size
    else:
        require(False,"Packed image is not PNG/JPEG")
    require(0<w<=8192 and 0<h<=8192 and w*h<=16*1024*1024,"Packed image dimensions exceed decoding budget")
    return w,h
def verified_texture(tex, colorspace):
    require(tex.type=="TEX_IMAGE" and not tex.inputs["Vector"].is_linked and tex.image and
        tex.projection=="FLAT" and tex.extension=="REPEAT" and tex.interpolation=="Linear",
        "Unsupported texture connection/sampling")
    image=tex.image
    space=image.colorspace_settings
    interop=getattr(space,"interop_id",None)
    desired_id="srgb_rec709_display" if colorspace=="sRGB" else "data"
    semantic=space.name==colorspace and (interop==desired_id if interop is not None else True)
    require(image.source=="FILE" and image.packed_file and len(image.packed_files)==1 and semantic
        and space.is_data==(colorspace=="Non-Color"), "Texture must be packed with "+colorspace+" color space")
    packed=image.packed_file
    require(0 < packed.size <= 16*1024*1024, "Packed image exceeds per-file budget")
    data=bytes(packed.data)
    packed_dimensions(data)
    return image


def verify_material(mat, default):
    require(mat.use_nodes and mat.node_tree, "Material must use a supported explicit Principled graph: "+mat.name)
    require(not no_drivers(mat) and not no_drivers(mat.node_tree), "Animated materials unsupported")
    tree=mat.node_tree
    nodes=list(tree.nodes)
    kinds=[n.type for n in nodes]
    require(kinds.count("BSDF_PRINCIPLED")==1 and kinds.count("OUTPUT_MATERIAL")==1
        and kinds.count("TEX_IMAGE")<=4 and kinds.count("SEPARATE_COLOR")<=1 and kinds.count("NORMAL_MAP")<=1
        and all(t in {"BSDF_PRINCIPLED","OUTPUT_MATERIAL","TEX_IMAGE","SEPARATE_COLOR","NORMAL_MAP"} for t in kinds),
        "Unsupported material graph (Principled/PBR canonical packed maps only): "+mat.name)
    shader=next(n for n in nodes if n.type=="BSDF_PRINCIPLED")
    out=next(n for n in nodes if n.type=="OUTPUT_MATERIAL")
    consumed={shader,out}
    used_links=set()
    images=set()
    roles=set()
    def link(socket,node_kind,output_name):
        require(len(socket.links)==1, "Expected one link for "+socket.name)
        edge=socket.links[0]
        require(edge.from_node.type==node_kind and edge.from_socket.name==output_name, "Unsupported input wiring: "+socket.name)
        used_links.add(edge);consumed.add(edge.from_node)
        return edge.from_node
    def map_texture(socket,colorspace,role):
        tex=link(socket,"TEX_IMAGE","Color")
        images.add(verified_texture(tex,colorspace));roles.add(role)
    require(link(out.inputs["Surface"],"BSDF_PRINCIPLED","BSDF")==shader and
        not out.inputs["Volume"].is_linked and not out.inputs["Displacement"].is_linked,
        "Unsupported material output: "+mat.name)
    allowed={"Base Color","Roughness","Metallic","Normal","Emission Color","Emission Strength"}
    for sock in shader.inputs:
        if sock.name in allowed:
            if hasattr(sock,"default_value"):
                require(finite(tuple_value(sock)), "Nonfinite material data")
            continue
        if hasattr(sock,"default_value") and sock.name in default.inputs:
            require(not sock.is_linked and tuple_value(sock)==tuple_value(default.inputs[sock.name]),
                "Unsupported nondefault material input "+sock.name+": "+mat.name)
        else:
            require(not sock.is_linked, "Unsupported linked material input "+sock.name)
    base=shader.inputs["Base Color"]
    require(all(0 <= c <= 1 for c in base.default_value), "Base color outside range")
    if base.is_linked: map_texture(base,"sRGB","baseColor")
    rough=shader.inputs["Roughness"];metal=shader.inputs["Metallic"]
    require(all(0 <= s.default_value <= 1 for s in (rough,metal)), "Invalid roughness/metallic")
    if rough.is_linked or metal.is_linked:
        require(rough.is_linked and metal.is_linked, "Packed metallic/roughness requires both canonical channels")
        split=link(rough,"SEPARATE_COLOR","Green")
        require(link(metal,"SEPARATE_COLOR","Blue")==split and split.mode=="RGB", "Only one RGB split with G roughness and B metallic")
        map_texture(split.inputs["Color"],"Non-Color","metallicRoughness")
    normal=shader.inputs["Normal"]
    if normal.is_linked:
        node=link(normal,"NORMAL_MAP","Normal")
        strength=node.inputs["Strength"]
        require(node.space=="TANGENT" and not node.uv_map and not strength.is_linked and
            0 <= strength.default_value <= 1, "Only tangent-space normal map with strength 0..1")
        map_texture(node.inputs["Color"],"Non-Color","normal")
    emission=shader.inputs["Emission Color"];strength=shader.inputs["Emission Strength"]
    require(not strength.is_linked and 0 <= strength.default_value <= 1 and
        all(0 <= c <= 1 for c in emission.default_value), "Emissive HDR/animated strength unsupported")
    if emission.is_linked:
        require(strength.default_value==1, "Textured emissions require strength 1")
        map_texture(emission,"sRGB","emissive")
    require(consumed==set(nodes) and used_links==set(tree.links), "Unused/unsupported material graph or extra links: "+mat.name)
    return images,roles

def evaluate_static_modifiers(o,scene):
    """Private, non-time-varying Mirror/Array/Triangulate snapshot."""
    mods=list(o.modifiers)
    require(1<=len(mods)<=4, "Static modifier chain exceeds count budget")
    growth=1
    for m in mods:
        require(m.show_viewport and m.show_render,"Disabled or render-differing modifier unsupported")
        require(not no_drivers(o),"Animated modifier owner unsupported")
        if m.type=="MIRROR":
            require(m.mirror_object is None and not any(m.use_bisect_axis), "Mirror external object or bisect unsupported")
            require(any(m.use_axis),"Mirror has no selected axis")
            growth*=2**sum(m.use_axis)
        elif m.type=="ARRAY":
            require(m.fit_type=="FIXED_COUNT" and 1<=m.count<=16 and not m.use_object_offset
                and m.offset_object is None and m.curve is None and m.start_cap is None and m.end_cap is None,
                "Array external object, curve/cap or nonfixed count unsupported")
            require(finite(m.constant_offset_displace) and finite(m.relative_offset_displace),"Nonfinite Array offset")
            growth*=m.count
        elif m.type=="TRIANGULATE":
            growth*=3
        else:
            require(False,"Unsupported static modifier: "+m.type)
        require(len(o.data.vertices)*growth<=MAX_VERTICES and len(o.data.loops)*growth<=MAX_LOOPS,
            "Static modifier worst-case growth exceeds budget")
    require(all(slot.link=="DATA" for slot in o.material_slots),"Object-linked evaluated material slots unsupported")
    # Regardless of modifier settings, audit the resulting mesh's actual
    # geometry and materials. Object data is replaced only in private Blender.
    deps=bpy.context.evaluated_depsgraph_get()
    evaluated=o.evaluated_get(deps)
    me=bpy.data.meshes.new_from_object(evaluated,preserve_all_data_layers=True,depsgraph=deps)
    require(me and 0<len(me.vertices)<=MAX_VERTICES and 0<len(me.loops)<=MAX_LOOPS,
        "Evaluated modifier mesh exceeds geometry budget")
    names=[m.type for m in mods]
    o.modifiers.clear()
    o.data=me
    return me,names

def main():
    infile, outfile, receipt, mode = sys.argv[sys.argv.index("--")+1:]
    host=(tuple(bpy.app.version),bpy.app.build_hash)
    with Path(infile).open("rb") as f:header=f.read(17)
    require(header in SOURCE_PROFILES,"Unqualified source header")
    expected_version,allowed=SOURCE_PROFILES[header]
    require(host in allowed,"Unqualified source/host pair: "+header.decode("ascii")+" / "+bpy.app.version_string)
    for directory in Path(infile).parent,*Path(infile).parents[1:]:
        require(not os.path.lexists(directory/".blender_project"),"Blender project marker outside private source profile")
    require(getattr(bpy.data,"project",None) is None,"Unexpected active Blender project before source load")
    require(not bpy.app.autoexec_fail, "Unexpected autoexec failure at startup")
    require(bpy.context.preferences.filepaths.use_scripts_auto_execute is False, "Auto execution is not disabled")
    require(bpy.ops.wm.open_mainfile(filepath=infile, load_ui=False, use_scripts=False)=={"FINISHED"}, "Failed to open source")
    require(tuple(bpy.data.version)==expected_version,"Unqualified source file subversion")
    require(getattr(bpy.data,"project",None) is None,"Unexpected active Blender project after source load")
    require(bpy.context.preferences.filepaths.use_scripts_auto_execute is False, "Auto execution is not disabled")
    require(not bpy.data.libraries and not bpy.data.texts, "Linked libraries or script texts not supported")
    require(len(bpy.data.scenes)==1 and bpy.context.scene is bpy.data.scenes[0], "Exactly one scene is required")
    scene = bpy.context.scene
    require(not scene.compositing_node_group and not scene.rigidbody_world, "Simulation/compositor is outside mesh bridge")
    require(not scene.sequence_editor or not scene.sequence_editor.strips, "Sequencer is outside mesh bridge")
    require(scene.unit_settings.scale_length==1, "Only unit scale 1 metre is qualified")
    require(1 <= len(scene.objects) <= 256, "Object count outside bridge budget")
    require(1 <= scene.render.fps <= 120 and scene.render.fps_base==1, "Unsupported frame rate")
    require(scene.frame_start >= 0 and scene.frame_end >= scene.frame_start and scene.frame_end-scene.frame_start <= 300,
        "Animation frame range outside budget")
    require(not no_drivers(scene), "Scene-level animation unsupported")
    used_materials = set()
    assignments={}
    evaluated_modifiers={}
    skin_owners={}
    armature_joints={}
    authored_vertices=0; authored_loops=0
    scene.frame_set(scene.frame_start)
    total_vertices = total_loops = bones = animation_sources = 0
    meshes = rigid_meshes = skinned_meshes = rigs = 0
    for o in scene.objects:
        require(o.type in {"MESH","ARMATURE","EMPTY"}, "Unsupported object type: "+o.type)
        require(o.instance_type=="NONE" and not o.constraints and not o.particle_systems
            and not o.rigid_body and not o.rigid_body_constraint, "Instance/constraint/simulation unsupported: " + o.name)
        require(not o.hide_render and not o.hide_viewport and o.visible_get(), "Hidden object unsupported: " + o.name)
        require(not list(o.keys()), "Custom object properties not included in this bridge: " + o.name)
        require(all(finite(row) for row in o.matrix_world), "Nonfinite object transform")
        animation_sources += int(no_drivers(o))
        if o.animation_data and o.animation_data.action: verify_object_animation(o,scene)
        if o.type=="ARMATURE":
            rigs += 1
            armature_joints[o.name]=sorted(b.name for b in o.data.bones)
            require(mode=="animated" and not no_drivers(o.data), "Armatures require animated mode")
            bones += len(o.data.bones)
            require(bones <= 256 and all(not b.constraints for b in o.pose.bones), "Unsupported rig constraints or bone count")
        if o.type!="MESH":
            continue
        meshes += 1
        me = o.data
        require(not no_drivers(me), "Mesh datablock animation unsupported")
        require(not list(me.keys()), "Custom mesh properties unsupported")
        authored_vertices += len(me.vertices)
        authored_loops += len(me.loops)
        require(authored_vertices<=MAX_VERTICES and authored_loops<=MAX_LOOPS and me.polygons, "Source topology exceeds budget")
        require(len(me.uv_layers)<=1 and len(me.color_attributes)==0, "Only one UV set, no vertex color supported initially")
        require(not me.shape_keys, "Shape key source semantics not yet qualified in this bridge")
        mods=list(o.modifiers)
        if mode=="static" and mods:
            me,names=evaluate_static_modifiers(o,scene)
            evaluated_modifiers[o.name]=names
            mods=[]
        total_vertices += len(me.vertices)
        total_loops += len(me.loops)
        require(total_vertices <= MAX_VERTICES and total_loops <= MAX_LOOPS and me.polygons, "Evaluated topology exceeds budget or no polygons")
        require(len(me.uv_layers)<=1 and len(me.color_attributes)==0, "Unsupported evaluated UV/color layers")
        require(len(mods)<=1 and all(m.type=="ARMATURE" for m in mods), "Unsupported animated mesh modifiers: "+o.name)
        if mods:
            skinned_meshes += 1
            m = mods[0]
            require(mode=="animated" and m.object and m.object.type=="ARMATURE" and m.object in scene.objects[:]
                and m.use_vertex_groups and not m.use_bone_envelopes and not m.use_deform_preserve_volume
                and not m.vertex_group and m.show_viewport and m.show_render,
                "Only vertex-group linear armature skinning supported")
            skin_owners[o.name]=m.object.name
            bone_names = {b.name for b in m.object.data.bones if b.use_deform}
            for vert in me.vertices:
                weights=[(o.vertex_groups[g.group].name,g.weight) for g in vert.groups if g.weight>0]
                require(1 <= len(weights) <= 8 and all(n in bone_names and math.isfinite(w) and w>0 for n,w in weights)
                    and abs(sum(w for n,w in weights)-1.0)<=1e-4, "Invalid 1..8 normalized deform weights")
        else:
            rigid_meshes += 1
        require(all(finite(v.co) for v in me.vertices), "Nonfinite mesh position")
        require(all(0 <= p.material_index < max(1,len(o.material_slots)) for p in me.polygons), "Invalid material assignment")
        used_slots={p.material_index for p in me.polygons}
        require(not o.material_slots or len(used_slots)==len(o.material_slots), "Unused material slots not supported by closed material assignment profile")
        for slot in o.material_slots:
            require(slot.material is not None, "Empty material slot unsupported")
            used_materials.add(slot.material)
        counts={}
        me.calc_loop_triangles()
        for triangle in me.loop_triangles:
            name=o.material_slots[triangle.material_index].material.name if o.material_slots else ""
            counts[name]=counts.get(name,0)+1
        assignments[o.name]=counts

    require(meshes>0 and len(used_materials)<=256, "No mesh or material count budget exceeded")
    if mode=="static":
        require(not animation_sources, "Static mode refuses animated objects")
    else:
        require(animation_sources>=1 and 1<=rigs<=8 and bones and skinned_meshes and set(skin_owners.values())==set(armature_joints), "Animated mode requires 1..8 used armatures, at least one source action and skinned parts")
    # Check images without resolving filenames or accessing external pixels.
    for image in bpy.data.images:
        if image.source=="FILE":
            require(image.packed_file, "Unpacked external image unsupported: " + image.name)
        else:
            require(image.type in {"RENDER_RESULT","COMPOSITING"} and image.source=="VIEWER",
                "Unsupported image source type: " + image.source)
    # A fresh default shader is used solely to recognize unsupported nondefault
    # inputs. It is local to this process and removed before export.
    temp = bpy.data.materials.new("__black_bridge_default")
    temp.use_nodes=True
    default = next(n for n in temp.node_tree.nodes if n.type=="BSDF_PRINCIPLED")
    images=set();material_roles={}
    for mat in used_materials:
        ims,roles=verify_material(mat,default)
        images.update(ims);material_roles[mat.name]=sorted(roles)
    require(sum(im.packed_file.size for im in images)<=MAX_PACKED, "Packed texture aggregate exceeds budget")
    dims=[packed_dimensions(bytes(im.packed_file.data)) for im in images]
    require(sum(w*h*4 for w,h in dims)<=64*1024*1024, "Decoded packed texture aggregate exceeds budget")
    bpy.data.materials.remove(temp)
    scene.frame_set(scene.frame_start)
    image_options=({"export_image_add_webp":False} if host==HOST_52 else {"export_image_add_compressed_images":False,"export_compressed_images_fallback":False,"export_use_ktx_compression":False})
    result = bpy.ops.export_scene.gltf(filepath=outfile, export_format="GLB", export_image_format="AUTO",
        use_active_scene=True, export_animations=(mode=="animated"), export_skins=(mode=="animated"),
        export_morph=False, export_frame_range=True, export_force_sampling=True,
        export_animation_mode="SCENE", export_anim_scene_split_object=False, export_anim_slide_to_zero=True, export_influence_nb=8, export_all_influences=False,
        export_apply=False, export_tangents=True, export_yup=True, export_cameras=False, export_lights=False,
        export_extras=False, export_attributes=False, export_meshopt_compression_enable=False,
        export_draco_mesh_compression_enable=False,
        export_optimize_animation_size=False,**image_options)
    require(result=={"FINISHED"}, "glTF export failed")
    Path(receipt).write_text(json.dumps({"status":"ok","version":list(bpy.app.version),
        "build_hash":bpy.app.build_hash.decode("ascii"),"source_header":header.decode("ascii"),
        "source_data_version":list(bpy.data.version),"mesh_objects":meshes,
        "vertices":total_vertices,"loops":total_loops,"bones":bones,
        "materials":len(used_materials),"packed_images":len(images),"material_map_roles":material_roles,
        "rigid_meshes":rigid_meshes,"skinned_meshes":skinned_meshes,
        "assignments":assignments,"authored_vertices":authored_vertices,"evaluated_modifiers":evaluated_modifiers,
        "skin_owners":skin_owners,"armature_joints":armature_joints,
        "frames":[scene.frame_start,scene.frame_end],"fps":scene.render.fps,
        "animation_sources":animation_sources,"mode":mode},sort_keys=True),encoding="utf-8")

main()
