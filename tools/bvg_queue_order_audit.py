"""V41: archived per-receiver counter proxy in actual compact queue order.
Candidate policies only use field features available before traversal. No GPU occupancy claim.
"""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_queue_classify import features
from bvg_pack_fallback_refinement import unpack
from bvg_queue_workload import slots
from bvg_traversal_telemetry import read
from bvg_chart_delta_audit import FILES
from bvg_queue_qualification import load_run
from visual_guardian_report import digest
def keys(f,policy):
    full,bounded,unknown,idx,edge=(f[k] for k in ("full","bounded","unknown","cell","edge"))
    if policy=="current":return (full*8+np.minimum(bounded//32,7))*32+(idx&31)
    if policy=="cost16":return (full*8+np.minimum(bounded//16,7))*32+(idx&31)
    if policy=="cost64":return (full*8+np.minimum(bounded//64,7))*32+(idx&31)
    if policy=="unknown":return (full*8+np.minimum(bounded//32,7))*32+np.minimum(unknown,7)*4+(idx&3)
    if policy=="spatial":return (full*8+np.minimum(bounded//32,7))*32+((idx^(idx>>5))&31)
    if policy=="weighted":return np.minimum((full*256+bounded)//32,71)*32+(idx&31)
    if policy=="edge":return (full*8+np.minimum(bounded//32,7))*32+edge.astype("i8")*16+(idx&15)
    raise ValueError(policy)
POLICIES=("current","cost16","cost64","unknown","spatial","weighted","edge")
def evaluate(root,fieldpath,refpath):
    root,fieldpath,refpath=map(Path,(root,fieldpath,refpath))
    field=unpack(fieldpath);ref=np.fromfile(refpath,"<u4")
    meta=json.loads(refpath.with_suffix(".json").read_text())
    if meta["source_sha256"]!=digest(fieldpath) or meta["output_sha256"]!=digest(refpath):raise ValueError("field provenance")
    out={}
    for v,res,w,h in (("main","1080p",1920,1080),("side","720p",1280,720),("close","720p",1280,720)):
        cap=root/f"v40_{v}_compact/capture";run=load_run(cap)
        old=root/f"v27_trace_{v}_{res}_on/capture";audit=json.loads((root/f"v27_trace_{v}_{res}_audit/report.json").read_text())
        if not audit["passed"] or digest(old/"traversal.raw")!=audit["fine_trace_sha256"] or any(digest(old/k)!=digest(cap/k) for k in FILES):raise ValueError("provenance")
        t,_,_=read(old,w,h,"on");ids=np.fromfile(cap/"queue_ids.raw","<u4");n=int(ids[0]);ids=ids[1:].astype("i8")
        rec=np.fromfile(cap/"queue_result.raw","<u4").reshape(-1,8)
        if len(ids)!=n or not np.array_equal(np.sort(ids),np.flatnonzero(t["calls"].ravel()>0)) or np.any((rec[ids,3]>>16)!=0x4251):raise ValueError("membership")
        pos=rec[ids,:3].copy().view("f4").astype("f8");f=features(pos,field,ref)
        node=(t["full"]+t["cached"]).ravel()[ids];tri=t["triangles"].ravel()[ids]
        # same stable order within each bucket for all policies; alternative predictions
        # are approximate because shader FP32 and narrow-boundary certificates differ.
        result={"queued":n,"actual_node_slots":slots(node),"actual_triangle_slots":slots(tri),"policies":{}}
        for p in POLICIES:
            k=keys(f,p)
            if np.any(k<0) or np.any(k>=2304):raise ValueError("key bounds")
            order=np.argsort(k,kind="stable")
            result["policies"][p]={"node_slots":slots(node[order]),"triangle_slots":slots(tri[order]),"occupied_buckets":int(np.unique(k).size)}
        result["current_key_descents"]=int((np.diff(keys(f,"current"))<0).sum())
        out[v]=result
    return out
if __name__=="__main__":
    p=argparse.ArgumentParser()
    for k in ("root","field","refinement","output"):p.add_argument(k,type=Path)
    a=p.parse_args();r=evaluate(a.root,a.field,a.refinement)
    with a.output.open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    for v,q in r.items():
        print(v,"actual",q["actual_node_slots"],q["actual_triangle_slots"],"key descents",q["current_key_descents"])
        print([(p,round(x["node_slots"]/q["actual_node_slots"],4),round(x["triangle_slots"]/q["actual_triangle_slots"],4),x["occupied_buckets"]) for p,x in q["policies"].items()])
