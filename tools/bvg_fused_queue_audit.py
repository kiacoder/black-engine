"""V38 compare same-build direct/fused/direct, exact full records and V27 traces."""
import argparse,csv,json
from pathlib import Path
import numpy as np
from bvg_queue_qualification import compare,frame_metrics,load_run
from bvg_direct_queue_audit import capacity,queue
from bvg_live_queue_audit import timings
from bvg_traversal_telemetry import read
from bvg_chart_delta_audit import FILES
from visual_guardian_report import digest

def resources(path,pixels,fused):
    r=capacity(path,pixels,True)
    p=path/"queue_fused_input.txt"
    if p.exists()!=fused:raise ValueError("fused evidence")
    if fused:
        if p.read_text().strip()!="0":raise ValueError("extra camera allocation")
        r["total_gpu_payload_bytes"]=r["device_buffer_bytes"]
    r["receiver_prepass_targets"]=0 if fused else 2
    return r

def evaluate(root):
    root=Path(root);out={}
    for view,res,w,h in (("main","1080p",1920,1080),("side","720p",1280,720),("close","720p",1280,720)):
        paths=[root/f"v38_{view}_{mode}_opt"/"capture" for mode in ("direct","fused","repeat")]
        rr=[load_run(p) for p in paths]
        if rr[0]["input_sha256"]!=rr[1]["input_sha256"] or rr[0]["input_sha256"]!=rr[2]["input_sha256"]:raise ValueError("same build")
        if rr[0]["command"][4:]!=rr[2]["command"][4:] or rr[0]["command"][4:]!=[x.replace("--bvg-live-queue-fused","--bvg-live-queue-direct") for x in rr[1]["command"][4:]]:raise ValueError("policy")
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
        pairs={key:compare(paths[i],paths[j]) for key,i,j in (("direct_repeat",0,2),("direct_fused",0,1),("repeat_fused",2,1))}
        dense=bool(np.array_equal(q[0][0],q[1][0]) and np.array_equal(q[2][0],q[1][0]))
        out[view]={"passed":telemetry and dense and all(x["exact"] for x in pairs.values()),"telemetry_exact":telemetry,"dense_results_exact":dense,"comparisons":pairs,"resources":dict(zip(("direct","fused","repeat"),caps)),"frame_timings":{k:frame_metrics(p) for k,p in zip(("direct","fused","repeat"),paths)},"queue_timings":{k:timings(p) for k,p in zip(("direct","fused","repeat"),paths)},"peak_c":max(max(r["temperatures_c"]) for r in rr)}
    return out

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root");p.add_argument("output");a=p.parse_args()
    r=evaluate(a.root)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    for k,v in r.items():
        print(k,"pass",v["passed"],"dense",v["dense_results_exact"],"telemetry",v["telemetry_exact"],"comparisons",{k:x["exact"] for k,x in v["comparisons"].items()})
        print("GPU payload",[x["total_gpu_payload_bytes"] for x in v["resources"].values()],"GPU frame",[(k,x["gpu"]) for k,x in v["frame_timings"].items()])
        print("queue",[(k,x["combined"]) for k,x in v["queue_timings"].items()])
    raise SystemExit(0 if all(x["passed"] for x in r.values()) else 1)
