"""Independent actual-archive oracle using Blender's own Alembic importer.

Not the author-intent oracle: Blender 5.3 may export a different deformed
point sample when a mesh reappears after hidden frames. Both oracles retained.
"""
import bpy, sys, json, hashlib
from pathlib import Path
assert tuple(bpy.app.version)==(5,3,0) and bpy.app.build_hash==b"02f0899d78e3"
source,output=map(Path,sys.argv[sys.argv.index("--")+1:]);source=source.resolve(strict=True);output=output.resolve()
bpy.ops.object.select_all(action="SELECT");bpy.ops.object.delete(use_global=False)
s=bpy.context.scene
s.render.fps=30;s.render.fps_base=1;s.frame_start=11;s.frame_end=15
assert bpy.ops.wm.alembic_import(filepath=str(source),scale=1,set_frame_range=False,as_background_job=False)=={"FINISHED"}
assert {o.name for o in s.objects if o.type=="MESH"}=={"Anchor","SwitchPanel"}
result={"version":list(bpy.app.version),"build":bpy.app.build_hash.decode(),
        "kind":"independent Blender Alembic re-import geometry oracle","frames":[],"fps":30,
        "up":"Y","meters_per_unit":1,"source_sha256":hashlib.sha256(source.read_bytes()).hexdigest()}
for frame in range(11,16):
    s.frame_set(frame)
    dg=bpy.context.evaluated_depsgraph_get();row={"frame":frame,"seconds":frame/30.,"objects":{}}
    for obj in s.objects:
        if obj.type!="MESH" or obj.hide_render: continue
        ev=obj.evaluated_get(dg)
        if ev.hide_render:continue
        mesh=ev.to_mesh();mesh.calc_loop_triangles()
        normal_matrix=ev.matrix_world.to_3x3().inverted().transposed();buckets={}
        for face in mesh.loop_triangles:
            name=ev.material_slots[face.material_index].material.name
            points=[]
            for loop_id in face.loops:
                v=mesh.vertices[mesh.loops[loop_id].vertex_index]
                p=ev.matrix_world@v.co
                # Importer custom authored corner normals, not recomputed
                # geometric face normals when source stores corner data.
                n=normal_matrix@mesh.corner_normals[loop_id].vector;n.normalize()
                u,vv=mesh.uv_layers.active.data[loop_id].uv
                points.append({"position":[p.x,p.z,-p.y],"normal":[n.x,n.z,-n.y],"uv":[float(u),1-float(vv)]})
            buckets.setdefault(name,[]).append(points)
        row["objects"][obj.name]=buckets
        ev.to_mesh_clear()
    result["frames"].append(row)
output.write_text(json.dumps(result,indent=2,sort_keys=True)+"\n",encoding="utf-8")
print("Blender ABC reimport oracle",source.name,[(r["frame"],{k:list(v) for k,v in r["objects"].items()}) for r in result["frames"]])
