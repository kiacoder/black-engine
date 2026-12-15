"""V40 strict same-build qualification; separate uninstrumented performance and profile."""
import argparse,csv,json
from pathlib import Path
import numpy as np
from bvg_queue_qualification import compare,frame_metrics,load_run
from bvg_direct_queue_audit import queue
from bvg_live_queue_audit import timings
from bvg_queue_stage_profile import profile
from bvg_traversal_telemetry import read
from bvg_chart_delta_audit import FILES
from visual_guardian_report import digest
def resources(p,pixels,compact,overflow=False):
    with (p/"queue_capacity.csv").open() as f: rows=list(csv.DictReader(f))
    if len(rows)!=1:raise ValueError("capacity row")
    r={k:int(v) for k,v in rows[0].items()};n=r["capacity"]
    expected=(4 if compact else 8)*pixels+36*n+2304*4+20
    if n!=(pixels+(99 if overflow else 3))//(100 if overflow else 4) or r["direct_input"]!=1 or r["device_buffer_bytes"]!=expected:raise ValueError("capacity/payload")
    if not 0<r["requested"]<=pixels or r["published"]!=(r["requested"] if r["requested"]<=n else 0):raise ValueError("publication contract")
    if overflow!=(r["requested"]>n):raise ValueError("overflow contract")
    if (p/"queue_fused_input.txt").read_text().strip()!="0" or (p/"queue_compact_input.txt").exists()!=compact:raise ValueError("mode")
    return r
def evaluate(root):
    root=Path(root);out={}
    for view,res,w,h in (("main","1080p",1920,1080),("side","720p",1280,720),("close","720p",1280,720)):
        paths=[root/f"v40_{view}_{mode}"/"capture" for mode in ("fused","compact","repeat")]
        rr=[load_run(p) for p in paths]
        if len({json.dumps(x["input_sha256"],sort_keys=True) for x in rr})!=1:raise ValueError("same build")
        if rr[0]["command"][4:]!=rr[2]["command"][4:] or rr[0]["command"][4:]!=[x.replace("--bvg-live-queue-compact","--bvg-live-queue-fused") for x in rr[1]["command"][4:]]:raise ValueError("policy")
        caps=[resources(p,w*h,i==1) for i,p in enumerate(paths)]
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
        pairs={key:compare(paths[i],paths[j]) for key,i,j in (("fused_repeat",0,2),("fused_compact",0,1),("repeat_compact",2,1))}
        dense=bool(np.array_equal(q[0][0],q[1][0]) and np.array_equal(q[2][0],q[1][0]))
        out[view]={"passed":telemetry and dense and all(x["exact"] for x in pairs.values()),"telemetry_exact":telemetry,"dense_results_exact":dense,"comparisons":pairs,"resources":dict(zip(("fused","compact","repeat"),caps)),"frame_timings":{k:frame_metrics(p) for k,p in zip(("fused","compact","repeat"),paths)},"queue_timings":{k:timings(p) for k,p in zip(("fused","compact","repeat"),paths)},"peak_c":max(max(r["temperatures_c"]) for r in rr)}
    a=root/"v40_side_fused/capture";b=root/"v40_side_overflow/capture";p=resources(b,921600,True,True)
    if p["requested"]!=out["side"]["resources"]["compact"]["requested"]:raise ValueError("overflow requests")
    if not np.array_equal(np.fromfile(b/"queue_ids.raw","<u4"),[0]) or np.any(np.fromfile(b/"queue_result.raw","<u4")):raise ValueError("stale map")
    out["overflow"]={"comparison":compare(a,b),"resources":p}
    out["profile"]={}
    for m in ("fused","compact"):
        a=root/f"v40_main_{m}/capture";b=root/f"v40_main_{m}_profile/capture"
        out["profile"][m]={"profile":profile(b),"comparison":compare(a,b),"dense_exact":digest(a/"queue_result.raw")==digest(b/"queue_result.raw")}
    return out
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root");p.add_argument("output");a=p.parse_args()
    r=evaluate(a.root)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    for k in ("main","side","close"):
        v=r[k];print(k,"pass",v["passed"],"payload",[x["device_buffer_bytes"] for x in v["resources"].values()],"GPU",[(k,x["gpu"]) for k,x in v["frame_timings"].items()],"queue+resolve",[(k,x["combined"]) for k,x in v["queue_timings"].items()])
    print("overflow",r["overflow"]);print("profile",[(m,{k:v["median_ms"] for k,v in p["profile"]["stages"].items()},p["comparison"]["exact"],p["dense_exact"]) for m,p in r["profile"].items()])
    raise SystemExit(0 if all(r[k]["passed"] for k in ("main","side","close")) and r["overflow"]["comparison"]["exact"] and all(p["comparison"]["exact"] and p["dense_exact"] for p in r["profile"].values()) else 1)
