"""Rebind BVG surface-field manifest metadata only after exact GI snapshot equivalence.

The source field/chart/oriented/triangle payloads are never recomputed or edited.
Only their provenance fingerprints are updated, and only when the old and new
scene manifests export byte-identical GI snapshots and the runtime GI geometry
block matches that snapshot exactly.
"""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_gi_contact_chart_audit import fnv
from visual_guardian_report import digest

def words(path):
    a=np.fromfile(path,"<u4")
    if not len(a):raise ValueError("empty field: "+str(path))
    return a

def write_new(path,a):
    path=Path(path)
    with path.open("xb") as f:a.astype("<u4",copy=False).tofile(f)
    return path

def main():
    root=Path(__file__).resolve().parents[1]
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--analysis",type=Path,default=root/"artifacts/project-horizon/analysis/gi_quality_v31_operations_repaired")
    p.add_argument("--visual",type=Path,default=root/"artifacts/visual_guardian/v58_gi_manifest_equivalence")
    p.add_argument("--archived-manifest",type=Path,default=root/"artifacts/project-horizon/scenes/v63_operations_repaired/scene_pre_dec07_seam_repair.txt")
    p.add_argument("--current-manifest",type=Path,default=root/"artifacts/project-horizon/scenes/v63_operations_repaired/scene.txt")
    p.add_argument("--capture",type=Path,default=root/"artifacts/visual_guardian/v56_perf_v46config_chart50_current/capture")
    a=p.parse_args();d=a.analysis;v=a.visual
    old_gip=v/"archived.gip";new_gip=v/"current.gip";source_gip=d/"scene.gip"
    if not all(x.is_file() for x in (old_gip,new_gip,source_gip,a.archived_manifest,a.current_manifest,a.capture/"camera.raw",a.capture/"light_records.raw")):
        raise ValueError("missing immutable equivalence evidence")
    old=old_gip.read_bytes();new=new_gip.read_bytes();source=source_gip.read_bytes()
    if old!=new or old!=source:raise ValueError("GI snapshot exports are not byte-identical")
    gip=np.frombuffer(old,"<u4")
    if len(gip)<4 or gip[0]!=0x47495331 or len(gip)!=4+int(gip[1])+int(gip[2])+int(gip[3]):
        raise ValueError("GI snapshot ABI")
    f=words(d/"tight.field");vulkan=words(d/"vulkan.field")
    if f[0]!=0x47495738 or f[1]!=len(f) or int(f[3])!=int(gip[1]):
        raise ValueError("runtime field ABI or geometry count")
    if not np.array_equal(gip[4:4+int(gip[1])],f[16:16+int(f[3])]):
        raise ValueError("runtime GI geometry differs from exported scene snapshot")
    if vulkan[0]!=0x47495735 or vulkan[2:].shape[0]>f[2:].shape[0] or not np.array_equal(vulkan[2:],f[2:2+len(vulkan)-2]):
        raise ValueError("tight field is not an append-only derivative of the validated Vulkan field")
    c=words(d/"surface_mesh_refined_v54_chart50.field")
    o=words(d/"surface_oriented_expanded_v54_chart50_runtime.field")
    t=words(d/"surface_triangle_warped_v54_chart50_runtime.field")
    if c[0]!=0x42534733 or c[1]!=len(c) or len(c)<141:
        raise ValueError("chart field ABI")
    if o[0]!=0x424f4731 or o[1]!=len(o) or t[0]!=0x42544732 or t[1]!=len(t):
        raise ValueError("oriented/triangle ABI")
    meta=c[-141:]
    old_manifest=fnv(a.archived_manifest.read_bytes())
    new_manifest=fnv(a.current_manifest.read_bytes())
    if meta[:2].tolist()!=fnv(f) or meta[2:4].tolist()!=old_manifest:
        raise ValueError("source chart does not bind to exact base field and archived manifest")
    cam=np.fromfile(a.capture/"camera.raw","<f4").reshape(48,4)
    light=np.fromfile(a.capture/"light_records.raw","<u4")
    expected=np.concatenate((cam[5:7].view("<u4").reshape(-1),cam[46,2:3].view("<u4"),light))
    if len(expected)!=137 or not np.array_equal(meta[4:],expected):
        raise ValueError("chart sun/emitter provenance mismatch")
    old_chart_hash=fnv(c)
    if o[4:6].tolist()!=fnv(f) or o[6:8].tolist()!=old_chart_hash:
        raise ValueError("oriented field source fingerprints")
    if t[4:6].tolist()!=fnv(o) or t[6:8].tolist()!=old_chart_hash:
        raise ValueError("triangle field source fingerprints")
    # Change exactly the two manifest fingerprint words in the chart field.
    cn=c.copy();cn[-139:-137]=new_manifest
    new_chart_hash=fnv(cn)
    on=o.copy();on[6:8]=new_chart_hash
    new_oriented_hash=fnv(on)
    tn=t.copy();tn[4:6]=new_oriented_hash;tn[6:8]=new_chart_hash
    names={
        "chart":d/"surface_mesh_refined_v54_manifest_rebound.field",
        "oriented":d/"surface_oriented_expanded_v54_manifest_rebound_runtime.field",
        "triangle":d/"surface_triangle_warped_v54_manifest_rebound_runtime.field"}
    for out in names.values():
        if out.exists():raise FileExistsError(out)
    write_new(names["chart"],cn);write_new(names["oriented"],on);write_new(names["triangle"],tn)
    sha={k:digest(x) for k,x in names.items()}
    for k,x,src in (("chart",names["chart"],d/"surface_mesh_refined_v54_chart50.json"),
                    ("oriented",names["oriented"],d/"surface_oriented_expanded_v54_chart50_runtime.json"),
                    ("triangle",names["triangle"],d/"surface_triangle_warped_v54_chart50_runtime.json")):
        side=json.loads(src.read_text(encoding="utf-8"))
        side["manifest_rebind"]={"method":"exact GI snapshot equivalence; metadata fingerprints only",
            "archived_manifest_sha256":digest(a.archived_manifest),"current_manifest_sha256":digest(a.current_manifest),
            "archived_gip_sha256":digest(old_gip),"current_gip_sha256":digest(new_gip),
            "source_scene_gip_sha256":digest(source_gip),"tight_field_sha256":digest(d/"tight.field"),
            "payload_changed":False}
        side["output_sha256"]=sha[k]
        if k=="chart":side["manifest_sha256"]=digest(a.current_manifest)
        else:
            side["chart_sha256"]=sha["chart"]
            side["manifest_sha256"]=digest(a.current_manifest)
        if k=="triangle":side["oriented_sha256"]=sha["oriented"]
        x.with_suffix(".json").write_text(json.dumps(side,indent=2),encoding="utf-8")
    proof={
        "status":"PASS",
        "scope":"metadata-only manifest rebinding; no GI radiance, chart, oriented patch, triangle patch, geometry or shader payload changed",
        "archived_manifest":{"path":str(a.archived_manifest),"sha256":digest(a.archived_manifest),"fnv64_words":old_manifest},
        "current_manifest":{"path":str(a.current_manifest),"sha256":digest(a.current_manifest),"fnv64_words":new_manifest},
        "snapshot":{"archived_sha256":digest(old_gip),"current_sha256":digest(new_gip),"source_scene_gip_sha256":digest(source_gip),
            "byte_identical":True,"words":len(gip),"geometry_words":int(gip[1]),"transport_words":int(gip[2]),"receiver_words":int(gip[3])},
        "runtime_gi_field":{"tight_sha256":digest(d/"tight.field"),"vulkan_sha256":digest(d/"vulkan.field"),
            "geometry_block_matches_snapshot":True,"tight_is_append_only_vulkan_derivative":True},
        "source_fingerprints":{"chart_base_field":fnv(f),"chart_archived_manifest":old_manifest,
            "chart_current_manifest":new_manifest,"oriented_source_chart":old_chart_hash,
            "oriented_rebound_chart":new_chart_hash,"triangle_rebound_oriented":new_oriented_hash},
        "source_files":{"chart":digest(d/"surface_mesh_refined_v54_chart50.field"),
            "oriented":digest(d/"surface_oriented_expanded_v54_chart50_runtime.field"),
            "triangle":digest(d/"surface_triangle_warped_v54_chart50_runtime.field")},
        "outputs":{k:{"path":str(v),"sha256":sha[k],"words_changed":2 if k=="chart" else (2 if k=="oriented" else 4)} for k,v in names.items()},
        "capture_camera_and_light_metadata_match":True,
        "decision":"The current scene's interior GI snapshot and runtime GI geometry are exactly identical to the archived bake inputs. Rebinding only the manifest fingerprint is therefore valid for this bounded GI region; it is not a general scene-wide GI rebake."}
    out=v/"manifest_rebind_proof.json"
    with out.open("x",encoding="utf-8") as file:json.dump(proof,file,indent=2)
    print(json.dumps(proof,indent=2))
if __name__=="__main__":main()
