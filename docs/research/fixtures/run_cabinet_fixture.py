"""Deterministic Blender research fixture. Run with --background --factory-startup --python-exit-code 1 --python this.py -- OUT."""
import array
import bpy
import hashlib
import json
import math
import sys
import time
from pathlib import Path
from mathutils import Vector

start = time.perf_counter()
out = Path(sys.argv[sys.argv.index("--") + 1])
out.mkdir(exist_ok=True, parents=True)
bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete(use_global=False)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
scene.render.engine = 'CYCLES'
scene.cycles.device = 'CPU'
scene.cycles.samples = 10
scene.cycles.use_denoising = True
scene.render.resolution_x = 640
scene.render.resolution_y = 500
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = "PNG"
scene.world.use_nodes = True
scene.world.node_tree.nodes["Background"].inputs[0].default_value = (.20, .23, .29, 1)
scene.world.node_tree.nodes["Background"].inputs[1].default_value = .35
scene.render.fps = 30
bpy.context.preferences.filepaths.save_version = 0

def mat(name, rgb, rough, metallic):
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*rgb, 1)
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*rgb, 1)
    p.inputs["Roughness"].default_value = rough
    p.inputs["Metallic"].default_value = metallic
    return m

ash = mat("Slate laminate", (.132, .155, .174), .56, .06)
door_mat = mat("Silver gray laminate", (.27, .30, .33), .45, .05)
steel = mat("Satin silver", (.60, .65, .71), .31, .75)
floor_mat = mat("Graphite stage", (.066, .078, .094), .75, .04)
dark = mat("Black interior", (.043, .048, .06), .70, .0)

def box(name, pos, dimensions, material, parent=None, bevel=.006, target=None):
    if target is None:
        bpy.ops.mesh.primitive_cube_add(size=1)
        obj = bpy.context.object
    else:
        bpy.ops.mesh.primitive_cube_add(size=1)
        obj = target
        temp = bpy.context.object
        obj.data = temp.data.copy()
        bpy.data.objects.remove(temp, do_unlink=True)
    obj.name = name
    obj.parent = parent
    obj.location = pos
    for v in obj.data.vertices:
        for i in range(3):
            v.co[i] *= dimensions[i]
    obj.data.materials.clear()
    obj.data.materials.append(material)
    if bevel and not obj.modifiers:
        mod = obj.modifiers.new("Edge radius", "BEVEL")
        mod.width = bevel
        mod.segments = 3
        obj.modifiers.new("Weighted shading", "WEIGHTED_NORMAL")
    return obj

box("room.floor", (0,0,-.045), (200,200,.08), floor_mat)
box("cabinet.top", (0,0,1.10), (1.10,.55,.055), ash)
box("cabinet.base", (0,0,.13), (1.04,.516,.06), ash)
box("cabinet.back", (0,.244,.608), (1.04,.028,.9), dark)
for sign, side in ((-1,"left"),(1,"right")):
    box("cabinet.side."+side,(sign*.505,0,.61),(.038,.516,.92),ash)
    for y, row in ((-.19,"front"),(.19,"back")):
        box("cabinet.foot."+side+"."+row,(sign*.43,y,.047),(.065,.065,.09),steel,bevel=.004)
box("cabinet.shelf",(0,.013,.61),(1,.465,.023),dark)
hinge = bpy.data.objects.new("cabinet.hinge",None)
scene.collection.objects.link(hinge)
hinge.location = (-.482,-.288,0)
door = box("cabinet.door",(.480,-.012,.612),(.96,.034,.89),door_mat,hinge)
handle = box("cabinet.handle",(.855,-.054,.72),(.025,.037,.19),steel,hinge,bevel=.01)
for frame, degrees in ((1,0),(37,0),(58,-95)):
    hinge.rotation_euler.z = math.radians(degrees)
    hinge.keyframe_insert(data_path="rotation_euler",frame=frame,index=2)
scene.frame_end = 72

def camera(name, pos, scale):
    bpy.ops.object.camera_add(location=pos)
    cam = bpy.context.object
    cam.name = name
    cam.rotation_euler = (Vector((0,0,.58))-cam.location).to_track_quat("-Z","Y").to_euler()
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = scale
    return cam
cameras = [camera("camera.front",(0,-4,.64),1.78),camera("camera.angle",(2.25,-3.6,2.1),1.80)]
def area(name, pos, power, size):
    bpy.ops.object.light_add(type="AREA",location=pos)
    obj = bpy.context.object
    obj.name = name
    obj.rotation_euler = (Vector((0,0,.58))-obj.location).to_track_quat("-Z","Y").to_euler()
    obj.data.energy = power
    obj.data.shape = 'DISK'
    obj.data.size = size
area("light.key",(-2,-3,3.8),460,3)
area("light.fill",(3,-1,2.1),245,2.2)
area("light.rim",(1,2.1,3.2),520,2)

def f(values):
    return [round(float(x),6) or 0.0 for x in values]

def summarize():
    scene.frame_set(1)
    dg = bpy.context.evaluated_depsgraph_get()
    ans = {}
    for ob in scene.objects:
        state = {"type":ob.type, "parent":ob.parent.name if ob.parent else None,
                 "matrix":[f(row) for row in ob.matrix_world]}
        if ob.type == 'MESH':
            mesh = ob.evaluated_get(dg).data
            state.update(vertices=[f(v.co) for v in mesh.vertices],
                         faces=[list(p.vertices) for p in mesh.polygons],
                         uv={layer.name:[f(v.uv) for v in layer.data] for layer in mesh.uv_layers},
                         materials=[(m.name,*[pval(m,k) for k in ("Base Color","Roughness","Metallic")])
                                    for m in mesh.materials])
        elif ob.type == 'LIGHT':
            state.update(energy=ob.data.energy,size=ob.data.size,color=f(ob.data.color))
        elif ob.type == 'CAMERA':
            state.update(projection=ob.data.type,ortho_scale=ob.data.ortho_scale)
        ans[ob.name]=hashlib.sha256(json.dumps(state,sort_keys=True).encode()).hexdigest()
    ans["scene.render"] = (scene.render.engine,scene.render.resolution_x,scene.render.resolution_y,scene.render.fps)
    ans["scene.world"] = f(scene.world.node_tree.nodes["Background"].inputs[0].default_value)
    ans["cabinet.hinge.samples"] = []
    min_gap = math.inf
    for frame in range(1,73):
        scene.frame_set(frame)
        ans["cabinet.hinge.samples"].append(f(hinge.rotation_euler))
        # Conservative separator for this fixture: every door/handle box corner
        # must stay forward of the nearest fixed cabinet face (top at Y=-0.275).
        for ob in (door,handle):
            min_gap = min(min_gap, -.275-max((ob.matrix_world @ Vector(c)).y for c in ob.bound_box))
    scene.frame_set(1)
    return ans, min_gap
def pval(m,key):
    v=m.node_tree.nodes["Principled BSDF"].inputs[key].default_value
    return round(v,6) if isinstance(v,float) else f(v)
def difference(a,b):
    return sorted(k for k in a.keys()|b.keys() if a.get(k)!=b.get(k))

def render(label):
    for camera_ob in cameras:
        scene.camera=camera_ob
        scene.render.filepath=str(out/(label+"-"+camera_ob.name.split(".")[1]+".png"))
        bpy.ops.render.render(write_still=True)

before, old_gap=summarize()
scene.camera=cameras[1]
bpy.ops.wm.save_as_mainfile(filepath=str(out/"Cabinet-Before.blend"))
render("before")
box("cabinet.handle",(.859,-.059,.72),(.095,.043,.041),steel,hinge,target=handle)
after, new_gap=summarize()
assert difference(before,after)==["cabinet.handle"], difference(before,after)
assert old_gap>.005 and new_gap>.005
assert before["cabinet.hinge.samples"][35]==[0,0,0]
assert abs(before["cabinet.hinge.samples"][57][2]-math.radians(-95))<1e-5
scene.camera=cameras[1]
bpy.ops.wm.save_as_mainfile(filepath=str(out/"Cabinet-After.blend"))
render("after")
# Simulate a bad edit touching unrelated model, camera, material, or animation.
# All of these mutations are deliberately restricted to the scratch fixture.
faults = {}
top=bpy.data.objects["cabinet.top"]
orig_x=top.location.x
top.location.x+=.01
faults["unrelated_transform"]=difference(after,summarize()[0])
top.location.x=orig_x
orig_scale=cameras[0].data.ortho_scale
cameras[0].data.ortho_scale+=.1
faults["changed_camera"]=difference(after,summarize()[0])
cameras[0].data.ortho_scale=orig_scale
door_mat.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value=.18
faults["changed_material"]=difference(after,summarize()[0])
door_mat.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value=.45
scene.frame_set(58)
hinge.rotation_euler.z=math.radians(-83)
hinge.keyframe_insert(data_path="rotation_euler",frame=58,index=2)
faults["changed_hinge_animation"]=difference(after,summarize()[0])
for case, expected in {
 "unrelated_transform":"cabinet.top", "changed_camera":"camera.front",
 "changed_material":"cabinet.door", "changed_hinge_animation":"cabinet.hinge.samples"
}.items():
    assert faults[case]==[expected], (case,faults[case])

bpy.ops.wm.open_mainfile(filepath=str(out/"Cabinet-After.blend"),load_ui=False)
scene=bpy.context.scene
hinge=bpy.data.objects["cabinet.hinge"]
door=bpy.data.objects["cabinet.door"]
handle=bpy.data.objects["cabinet.handle"]
reloaded, reload_gap=summarize()
assert not difference(after,reloaded), difference(after,reloaded)
assert abs(new_gap-reload_gap)<1e-6

def image_diff(name):
    x=bpy.data.images.load(str(out/("before-"+name+".png")),check_existing=False)
    y=bpy.data.images.load(str(out/("after-"+name+".png")),check_existing=False)
    w,h=x.size
    assert (w,h)==tuple(y.size)
    a=array.array('f',[0])*(w*h*4)
    b=array.array('f',[0])*(w*h*4)
    x.pixels.foreach_get(a)
    y.pixels.foreach_get(b)
    hits=[(i//4%w,h-1-i//(4*w)) for i in range(0,len(a),4)
          if max(abs(a[i+c]-b[i+c]) for c in (0,1,2))>4/255]
    assert hits
    return {"pixels_over_4_of_255":len(hits), "size":[w,h],
            "changed_bbox_top_left_xyxy":[min(p[0] for p in hits),min(p[1] for p in hits),
                                         max(p[0] for p in hits),max(p[1] for p in hits)]}
stats={"blender":bpy.app.version_string,"changed_records":difference(before,after),
       "records_compared":len(before),"faults_detected":faults,"save_reload":"PASS",
       "hinge_frames_sampled":72,"min_gap_mm":[round(v*1000,2) for v in (old_gap,new_gap)],
       "render_difference":{name:image_diff(name) for name in ("front","angle")},
       "wall_seconds_including_four_renders":round(time.perf_counter()-start,2)}
(out/"results.json").write_text(json.dumps(stats,indent=2)+"\n",encoding="utf-8")
print("CABINET_RESEARCH_PASS",json.dumps(stats))
