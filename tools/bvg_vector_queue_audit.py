"""V44 native aligned-geometry alias qualification against V42."""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_queue_qualification import compare,frame_metrics,load_run
from bvg_compact_queue_audit import resources
from bvg_direct_queue_audit import queue
from bvg_live_queue_audit import timings
from bvg_queue_stage_profile import profile
from bvg_traversal_telemetry import read
from bvg_queue_workload import slots
from bvg_chart_delta_audit import FILES
from visual_guardian_report import digest
def evaluate(root):
    root=Path(root);out={}
    proof=json.loads((root/"v43_geometry_vector_audit.json").read_text())
    geometry=proof["layout"]["geometry_prefix_bytes"]
    for view,res,w,h in (("main","1080p",1920,1080),("side","720p",1280,720),("close","720p",1280,720)):
        modes=("weighted","vector","repeat")
        paths=[root/f"v44_{view}_{mode}"/"capture" for mode in modes]
        rr=[load_run(p) for p in paths]
        if len({json.dumps(x["input_sha256"],sort_keys=True) for x in rr})!=1:raise ValueError("same build")
        if rr[0]["command"][4:]!=rr[2]["command"][4:] or rr[0]["command"][4:]!=[x.replace("--bvg-live-queue-vector","--bvg-live-queue-weighted") for x in rr[1]["command"][4:]]:raise ValueError("policy")
        caps=[resources(p,w*h,True) for p in paths]
        for i,p in enumerate(paths):
            evidence=p/"queue_vector_geometry.txt"
            if evidence.exists()!=(i==1) or (i==1 and int(evidence.read_text())!=geometry):raise ValueError("geometry alias evidence")
        if caps[0]!=caps[1] or caps[0]!=caps[2]:raise ValueError("allocation regression")
        q=[queue(p,w*h) for p in paths]
        if any(c["published"]!=int(a.sum()) for c,(_,a) in zip(caps,q)):raise ValueError("capacity accounting")
        old=root/f"v27_trace_{view}_{res}_on"/"capture"
        audit=json.loads((root/f"v27_trace_{view}_{res}_audit"/"report.json").read_text())
        if not audit["passed"] or digest(old/"traversal.raw")!=audit["fine_trace_sha256"]:raise ValueError("trace provenance")
        if any(digest(old/f)!=digest(paths[1]/f) for f in (*FILES,"cluster_words.raw")):raise ValueError("trace inputs")
        t,_,_=read(old,w,h,"on")
        states=q[1][0][:,3];blocked=np.zeros(w*h,"u4");exhausted=blocked.copy()
        for k in range(8):
            v=(states>>(2*k))&3;blocked+=v==1;exhausted+=v==2
        telemetry=bool(np.array_equal(q[1][1],t["calls"].ravel()>0) and np.array_equal(q[1][0][:,7],t["calls"].ravel()) and np.array_equal(blocked,t["blocked"].ravel()) and np.array_equal(exhausted,t["exhausted"].ravel()))
        pairs={key:compare(paths[i],paths[j]) for key,i,j in (("weighted_repeat",0,2),("weighted_vector",0,1),("repeat_vector",2,1))}
        dense=bool(np.array_equal(q[0][0],q[1][0]) and np.array_equal(q[2][0],q[1][0]))
        proxy={}
        for m,p in zip(modes,paths):
            ids=np.fromfile(p/"queue_ids.raw","<u4")[1:]
            proxy[m]={"nodes":slots((t["full"]+t["cached"]).ravel()[ids]),"triangles":slots(t["triangles"].ravel()[ids])}
        out[view]={"passed":telemetry and dense and all(x["exact"] for x in pairs.values()),"telemetry_exact":telemetry,"dense_results_exact":dense,"comparisons":pairs,"resources":dict(zip(modes,caps)),"work_proxy":proxy,"frame_timings":{k:frame_metrics(p) for k,p in zip(modes,paths)},"queue_timings":{k:timings(p) for k,p in zip(modes,paths)},"peak_c":max(max(r["temperatures_c"]) for r in rr)}
    out["profile"]={}
    for m in ("weighted","vector"):
        a=root/f"v44_main_{m}/capture";b=root/f"v44_main_{m}_profile/capture"
        if m=="vector" and int((b/"queue_vector_geometry.txt").read_text())!=geometry:raise ValueError("profile geometry alias")
        out["profile"][m]={"profile":profile(b),"comparison":compare(a,b),"dense_exact":digest(a/"queue_result.raw")==digest(b/"queue_result.raw")}
    return out
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root");p.add_argument("output");a=p.parse_args()
    r=evaluate(a.root)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    for k in ("main","side","close"):
        v=r[k];print(k,"pass",v["passed"],"proxy",v["work_proxy"],"GPU",[(k,x["gpu"]) for k,x in v["frame_timings"].items()],"queue+resolve",[(k,x["combined"]) for k,x in v["queue_timings"].items()])
    print("profile",[(m,{k:v["median_ms"] for k,v in p["profile"]["stages"].items()},p["comparison"]["exact"],p["dense_exact"]) for m,p in r["profile"].items()])
    raise SystemExit(0 if all(r[k]["passed"] for k in ("main","side","close")) and all(p["comparison"]["exact"] and p["dense_exact"] for p in r["profile"].values()) else 1)
