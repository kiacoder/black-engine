import bpy, json, time, runpy, copy, math, statistics
from pathlib import Path
from mathutils import Matrix
root=Path(__file__).parent.resolve()
repo=root/"marso-study"/"skills"
def mod(rel):return runpy.run_path(str(repo/rel))
def timed(fn,n=10):
 t=[];r=None
 for _ in range(n):
  st=time.perf_counter();r=fn();t.append((time.perf_counter()-st)*1000)
 return r,{"p50_ms":statistics.median(t),"max_ms":max(t),"runs":n}
res={}
budget=mod("core/marso-image/scripts/prompt_budget.py")["check"]
cases=[("codepoints",2,True),("utf16",2,False),("utf8",2,False),("utf8",5,True)]
res["prompt_budget"]=[budget("A\U0001f600",limit,counting=mode) for mode,limit,_ in cases]
assert all(x["passed"]==c[2] for x,c in zip(res["prompt_budget"],cases))
check=mod("core/marso-scene-decompose/scripts/validate_graph.py")["check"]
def graph(n):
 return {"nodes":[{"global_id":str(i),"label":f"part-{i}","parent":None if i==0 else "0","relation":None if i==0 else "on-top-of","views":[{"image_id":"ref","bbox":[.1,.1,.2,.2]}],"seen_in":1} for i in range(n)]}
manifest={"images":[{"image_id":"ref"}]}
res["graph_scale"]={}
for n in (10,100,1000):
 g=graph(n);r,t=timed(lambda:check(g,manifest,None));assert not r[0];res["graph_scale"][str(n)]=t
g=graph(3);bad={}
for name,fn in [("cycle",lambda x:x["nodes"][0].update(parent="1",relation="part-of")),("missing_parent",lambda x:x["nodes"][1].update(parent="absent")),("duplicate",lambda x:x["nodes"][2].update(global_id="1")),("outside",lambda x:x["nodes"][1]["views"][0].update(bbox=[-1,.1,.2,.2])),("unknown_image",lambda x:x["nodes"][1]["views"][0].update(image_id="missing")),("nonfinite",lambda x:x["nodes"][1]["views"][0].update(bbox=[float("nan"),.1,.2,.2]))]:
 x=copy.deepcopy(g);fn(x);r=check(x,manifest,None);bad[name]={"rejected":bool(r[0]),"errors":r[0]}
assert all(bad[k]["rejected"] for k in ("cycle","missing_parent","duplicate","outside","unknown_image"))
res["graph_negative"]=bad
# Same Blender runtime, tiny authored meshes exercise independent known states.
audit=mod("blender/marso-blender-uv/scripts/audit_uv.py")["audit_uv"]
for o in list(bpy.data.objects):bpy.data.objects.remove(o,do_unlink=True)
def triangle(name,uv,offset):
 m=bpy.data.meshes.new(name);m.from_pydata([(offset,0,0),(offset+1,0,0),(offset,1,0)],[],[(0,1,2)]);m.update()
 o=bpy.data.objects.new(name,m);bpy.context.scene.collection.objects.link(o)
 l=m.uv_layers.new(name="UV");l.data[0].uv=uv[0];l.data[1].uv=uv[1];l.data[2].uv=uv[2];return o
a=triangle("A",[(.1,.1),(.4,.1),(.1,.4)],0)
b=triangle("B",[(.6,.6),(.9,.6),(.6,.9)],2)
bpy.context.view_layer.update()
r,t=timed(lambda:audit([a,b]));assert r["passed"];res["uv_positive"]={"summary":r,"timing":t}
b.data.uv_layers.active.data[0].uv=(.1,.1);b.data.uv_layers.active.data[1].uv=(.4,.1);b.data.uv_layers.active.data[2].uv=(.1,.4)
r=audit([a,b]);assert not r["passed"] and r["overlap_pairs"]==1;res["uv_overlap"]=r
c=triangle("C",[(.1,.1),(.1,.4),(.4,.1)],4);bpy.context.view_layer.update()
r=audit([c],allow_mirrored=False);assert not r["passed"];res["uv_mirror"]=r
c.data.uv_layers.active.data[0].uv=(1.1,.1);r=audit([c]);assert not r["passed"];res["uv_outside"]=r
snap=mod("blender/marso-blender-compose/scripts/snap_component.py")["snap_component"]
def empty(name,loc,parent=None):
 o=bpy.data.objects.new(name,None);bpy.context.scene.collection.objects.link(o);o.parent=parent;o.location=loc;return o
rt=empty("Moving",(0,0,0));src=empty("Source",(.25,.5,.75),rt);target=empty("Target",(2,3,4));target.rotation_euler=(.3,.1,.2)
bpy.context.view_layer.update()
r,t=timed(lambda:snap(rt,src,target,twist_degrees=45));assert r["position_error"]<1e-4 and r["angle_error_degrees"]<.1
res["snap"]={"result":r,"timing":t}
target.scale=(2,1,1);before=rt.matrix_world.copy()
try:snap(rt,src,target);res["snap_nonrigid_rejected"]=False
except ValueError:res["snap_nonrigid_rejected"]=True
assert res["snap_nonrigid_rejected"] and rt.matrix_world==before
# Inventory source, not a claim every skill was executed.
res["skill_inventory"]={cat:len(list((repo/cat).glob("*/SKILL.md"))) for cat in ("blender","core","unreal","workflows")}
(root/"marso-local-results.json").write_text(json.dumps(res,indent=2,allow_nan=False),encoding="utf-8")
print("MARSO LOCAL TESTS COMPLETE",json.dumps({"inventory":res["skill_inventory"],"graph":res["graph_scale"],"nonfinite_graph_rejected":bad["nonfinite"]["rejected"],"uv":res["uv_positive"]["timing"],"snap":res["snap"]}))
