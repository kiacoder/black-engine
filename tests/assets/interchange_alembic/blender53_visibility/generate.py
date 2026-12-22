"""Original 5.3 Alembic visibility and affine deformation with independent oracle."""
import bpy, math, sys, json, hashlib
from pathlib import Path
out=Path(sys.argv[sys.argv.index("--")+1])
out.mkdir(parents=True,exist_ok=True)
assert tuple(bpy.app.version)==(5,3,0) and bpy.app.build_hash==b"02f0899d78e3"
bpy.ops.object.select_all(action="SELECT");bpy.ops.object.delete(use_global=False)
bpy.data.orphans_purge(do_recursive=True)
s=bpy.context.scene
s.render.fps=30;s.render.fps_base=1;s.frame_start=11;s.frame_end=15
s.unit_settings.system="METRIC";s.unit_settings.scale_length=1
def make(name,verts,faces,materials,indices,uvs):
    m=bpy.data.meshes.new(name+"Mesh");m.from_pydata(verts,[],faces);m.update()
    o=bpy.data.objects.new(name,m);s.collection.objects.link(o)
    for name in materials:m.materials.append(bpy.data.materials.new(name))
    for f,i in zip(m.polygons,indices):f.material_index=i
    uv=m.uv_layers.new(name="UVMap")
    for l in m.loops:uv.data[l.index].uv=uvs[l.vertex_index]
    return o
anchor=make("Anchor",[(0,0,0),(.65,0,0),(.1,.45,0)],[(0,1,2)],["AnchorMat"],[0],[(.15,.22),(.94,.16),(.3,.84)])
anchor.location=(-2,.15,.25)
root=bpy.data.objects.new("MovingRoot",None);s.collection.objects.link(root)
panel=make("SwitchPanel",[(0,0,0),(1.2,.1,0),(1.4,.85,0),(.15,1.1,0),(2.0,.15,0),(2.55,.25,0),(2.2,.75,0)],
    [(0,1,2),(0,2,3),(4,5,6)],["Coat","Trim"],[0,0,1],
    [(.1,.15),(.8,.21),(.89,.82),(.17,.95),(.33,.2),(.95,.3),(.45,.87)])
panel.parent=root
panel.location=(.2,.45,.1);panel.rotation_euler=(.11,.07,.29);panel.scale=(.9,1.1,.8)
panel.shape_key_add(name="Basis")
key=panel.shape_key_add(name="TiltRaise")
for v in key.data:
    v.co.z+=.25+.21*v.co.x-.13*v.co.y
for frame in range(11,16):
    t=(frame-11)/4
    s.frame_set(frame)
    root.location=(.6*t,-.25*t,.15+.4*t)
    root.rotation_euler=(.13*t,.32*t,.27*t)
    root.scale=(1+.3*t,.85+.15*t,1.2-.15*t)
    root.keyframe_insert(data_path="location",frame=frame)
    root.keyframe_insert(data_path="rotation_euler",frame=frame)
    root.keyframe_insert(data_path="scale",frame=frame)
    key.value=t;key.keyframe_insert(data_path="value",frame=frame)
def oracle(visibility):
    result={"version":list(bpy.app.version),"build":bpy.app.build_hash.decode(),
        "frames":[],"fps":30,"up":"Y","meters_per_unit":1}
    for frame in range(11,16):
        s.frame_set(frame);dg=bpy.context.evaluated_depsgraph_get();row={"frame":frame,"seconds":frame/30.,"objects":{}}
        for o in (anchor,panel):
            if visibility and o.hide_render: continue
            ev=o.evaluated_get(dg);mesh=ev.to_mesh();mesh.calc_loop_triangles()
            normal_matrix=ev.matrix_world.to_3x3().inverted().transposed()
            buckets={}
            for face in mesh.loop_triangles:
                name=ev.material_slots[face.material_index].material.name
                corners=[]
                for loop_id in face.loops:
                    v=mesh.vertices[mesh.loops[loop_id].vertex_index]
                    p=ev.matrix_world@v.co; n=normal_matrix@face.normal; n.normalize()
                    u,vv=mesh.uv_layers.active.data[loop_id].uv
                    corners.append({"position":[p.x,p.z,-p.y],"normal":[n.x,n.z,-n.y],"uv":[float(u),1-float(vv)]})
                buckets.setdefault(name,[]).append(corners)
            row["objects"][o.name]=buckets
            ev.to_mesh_clear()
        result["frames"].append(row)
    return result
def export(name,visibility):
    s.frame_set(11)
    bpy.ops.object.select_all(action="SELECT")
    bpy.context.view_layer.objects.active=panel
    p=out/(name+".abc")
    opts=dict(filepath=str(p),start=11,end=15,xsamples=1,gsamples=1,selected=True,
        flatten=False,uvs=True,normals=True,face_sets=True,vcolors=False,export_hair=False,
        export_particles=False,use_instancing=False,packuv=True,orcos=False,
        export_custom_properties=False,triangulate=True,evaluation_mode="RENDER")
    props=set(bpy.ops.wm.alembic_export.get_rna_type().properties.keys())
    assert set(opts)<=props,set(opts)-props
    assert bpy.ops.wm.alembic_export(**opts)=={"FINISHED"}
    data=oracle(visibility);data["source_sha256"]=hashlib.sha256(p.read_bytes()).hexdigest()
    (out/(name+".oracle.json")).write_text(json.dumps(data,indent=2,sort_keys=True)+"\n",encoding="utf-8")
    print(name,p.stat().st_size,data["source_sha256"])
export("blender53_deform_affine",False)
for frame,hidden in [(11,False),(12,True),(13,True),(14,False),(15,False)]:
    s.frame_set(frame);panel.hide_render=hidden
    panel.keyframe_insert(data_path="hide_render",frame=frame)
export("blender53_deform_visibility",True)
# Both objects hidden at one exact authored frame. Native output must preserve
# the timeline and an empty frame, then reintroduce the same named parts.
for frame,hidden in [(11,False),(12,False),(13,True),(14,False),(15,False)]:
    s.frame_set(frame);anchor.hide_render=hidden
    anchor.keyframe_insert(data_path="hide_render",frame=frame)
export("blender53_deform_empty_visibility",True)
s.frame_set(11)
bpy.ops.wm.save_as_mainfile(filepath=str(out/"source.blend"),compress=False)
