"""Run only as trusted repository worker under Blender's disabled-autoexec CLI."""
import bpy
import json
import math
from pathlib import Path
import sys

PIN = (5, 2, 2)
PIN_HASH = b"d13f752e3b9c"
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

def tuple_value(socket):
    value = socket.default_value
    try:
        return tuple(value)
    except TypeError:
        return value

def verify_material(mat, default):
    require(mat.use_nodes and mat.node_tree, "Material must use a supported explicit Principled graph: " + mat.name)
    require(not no_drivers(mat) and not no_drivers(mat.node_tree), "Animated materials unsupported")
    tree = mat.node_tree
    nodes = list(tree.nodes)
    kinds = [n.type for n in nodes]
    require(kinds.count("BSDF_PRINCIPLED")==1 and kinds.count("OUTPUT_MATERIAL")==1
        and kinds.count("TEX_IMAGE")<=1 and all(t in {"BSDF_PRINCIPLED","OUTPUT_MATERIAL","TEX_IMAGE"} for t in kinds),
        "Unsupported material graph (only Principled/output/direct packed base image): " + mat.name)
    shader = next(n for n in nodes if n.type=="BSDF_PRINCIPLED")
    out = next(n for n in nodes if n.type=="OUTPUT_MATERIAL")
    surface = out.inputs["Surface"]
    require(len(surface.links)==1 and surface.links[0].from_node==shader and
        not out.inputs["Volume"].is_linked and not out.inputs["Displacement"].is_linked,
        "Unsupported material output: " + mat.name)
    allowed = {"Base Color","Roughness","Metallic"}
    for sock in shader.inputs:
        if sock.name in allowed:
            require(finite(tuple_value(sock)), "Nonfinite material data")
            if sock.name != "Base Color":
                require(not sock.is_linked and 0 <= sock.default_value <= 1, "Only scalar roughness/metallic supported")
            else:
                require(all(0 <= c <= 1 for c in sock.default_value), "Base color outside range")
        elif hasattr(sock,"default_value") and sock.name in default.inputs:
            require(not sock.is_linked and tuple_value(sock)==tuple_value(default.inputs[sock.name]),
                "Unsupported nondefault material input " + sock.name + ": "+mat.name)
        else:
            require(not sock.is_linked, "Unsupported linked material input "+sock.name)
    image = None
    if "TEX_IMAGE" in kinds:
        tex = next(n for n in nodes if n.type=="TEX_IMAGE")
        base = shader.inputs["Base Color"]
        require(len(base.links)==1 and base.links[0].from_node==tex and base.links[0].from_socket.name=="Color"
            and not tex.inputs["Vector"].is_linked and tex.image and tex.projection=="FLAT"
            and tex.extension=="REPEAT" and tex.interpolation=="Linear",
            "Unsupported texture connection/sampling: " + mat.name)
        image = tex.image
        require(image.source=="FILE" and image.packed_file and len(image.packed_files)==1 and
            image.colorspace_settings.name=="sRGB", "Only one packed sRGB PNG/JPEG image per material")
        packed = image.packed_file
        require(0 < packed.size <= 16*1024*1024, "Packed image exceeds per-file budget")
        data = bytes(packed.data)
        require(data.startswith(b"\x89PNG\r\n\x1a\n") or data.startswith(b"\xff\xd8"), "Packed image is not PNG/JPEG")
    else:
        require(not shader.inputs["Base Color"].is_linked, "Base color must be a scalar color or direct packed image")
    return image

def main():
    infile, outfile, receipt, mode = sys.argv[sys.argv.index("--")+1:]
    require(tuple(bpy.app.version)==PIN and bpy.app.build_hash==PIN_HASH,
        "Unqualified Blender version/build: " + bpy.app.version_string)
    require(not bpy.app.autoexec_fail, "Unexpected autoexec failure at startup")
    require(bpy.context.preferences.filepaths.use_scripts_auto_execute is False, "Auto execution is not disabled")
    require(bpy.ops.wm.open_mainfile(filepath=infile, load_ui=False, use_scripts=False)=={"FINISHED"}, "Failed to open source")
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
    total_vertices = total_loops = bones = animation_sources = 0
    meshes = 0
    for o in scene.objects:
        require(o.type in {"MESH","ARMATURE","EMPTY"}, "Unsupported object type: "+o.type)
        require(o.instance_type=="NONE" and not o.constraints and not o.particle_systems
            and not o.rigid_body and not o.rigid_body_constraint, "Instance/constraint/simulation unsupported: " + o.name)
        require(not o.hide_render and not o.hide_viewport and o.visible_get(), "Hidden object unsupported: " + o.name)
        require(not list(o.keys()), "Custom object properties not included in this bridge: " + o.name)
        require(all(finite(row) for row in o.matrix_world), "Nonfinite object transform")
        animation_sources += int(no_drivers(o))
        if o.type=="ARMATURE":
            require(mode=="animated" and not no_drivers(o.data), "Armatures require animated mode")
            bones += len(o.data.bones)
            require(bones <= 256 and all(not b.constraints for b in o.pose.bones), "Unsupported rig constraints or bone count")
        if o.type!="MESH":
            continue
        meshes += 1
        me = o.data
        require(not no_drivers(me), "Mesh datablock animation unsupported")
        require(not list(me.keys()), "Custom mesh properties unsupported")
        total_vertices += len(me.vertices)
        total_loops += len(me.loops)
        require(total_vertices <= MAX_VERTICES and total_loops <= MAX_LOOPS and me.polygons, "Mesh topology exceeds budget or no polygons")
        require(len(me.uv_layers)<=1 and len(me.color_attributes)==0, "Only one UV set, no vertex color supported initially")
        require(not me.shape_keys, "Shape key source semantics not yet qualified in this bridge")
        mods = list(o.modifiers)
        require(len(mods)<=1 and all(m.type=="ARMATURE" for m in mods), "Unsupported mesh modifiers: "+o.name)
        if mods:
            m = mods[0]
            require(mode=="animated" and m.object and m.object.type=="ARMATURE" and m.object in scene.objects[:]
                and m.use_vertex_groups and not m.use_bone_envelopes and not m.use_deform_preserve_volume
                and not m.vertex_group and m.show_viewport and m.show_render,
                "Only vertex-group linear armature skinning supported")
            bone_names = {b.name for b in m.object.data.bones if b.use_deform}
            for vert in me.vertices:
                weights=[(o.vertex_groups[g.group].name,g.weight) for g in vert.groups if g.weight>0]
                require(1 <= len(weights) <= 8 and all(n in bone_names and math.isfinite(w) and w>0 for n,w in weights)
                    and abs(sum(w for n,w in weights)-1.0)<=1e-4, "Invalid 1..8 normalized deform weights")
        elif mode=="animated":
            require(False,"Animated bridge requires only skinned mesh parts; rigid/static mix is not qualified")
        for slot in o.material_slots:
            require(slot.material is not None, "Empty material slot unsupported")
            used_materials.add(slot.material)
    require(meshes>0 and len(used_materials)<=256, "No mesh or material count budget exceeded")
    if mode=="static":
        require(not animation_sources, "Static mode refuses animated objects")
    else:
        require(animation_sources and bones, "Animated mode requires an animated armature")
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
    images=set()
    for mat in used_materials:
        im=verify_material(mat,default)
        if im: images.add(im)
    require(sum(im.packed_file.size for im in images)<=MAX_PACKED, "Packed texture aggregate exceeds budget")
    bpy.data.materials.remove(temp)
    scene.frame_set(scene.frame_start)
    result = bpy.ops.export_scene.gltf(filepath=outfile, export_format="GLB",
        use_active_scene=True, export_animations=(mode=="animated"), export_skins=(mode=="animated"),
        export_morph=False, export_frame_range=True, export_force_sampling=True,
        export_animation_mode="SCENE", export_anim_slide_to_zero=True, export_influence_nb=8, export_all_influences=False,
        export_apply=False, export_yup=True, export_cameras=False, export_lights=False,
        export_extras=False, export_attributes=False, export_meshopt_compression_enable=False,
        export_draco_mesh_compression_enable=False, export_image_add_webp=False,
        export_optimize_animation_size=False)
    require(result=={"FINISHED"}, "glTF export failed")
    Path(receipt).write_text(json.dumps({"status":"ok","version":list(bpy.app.version),
        "build_hash":bpy.app.build_hash.decode("ascii"),"mesh_objects":meshes,
        "vertices":total_vertices,"loops":total_loops,"bones":bones,
        "materials":len(used_materials),"packed_images":len(images),
        "frames":[scene.frame_start,scene.frame_end],"fps":scene.render.fps,
        "animation_sources":animation_sources,"mode":mode},sort_keys=True),encoding="utf-8")

main()
