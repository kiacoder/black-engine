"""V36 same-build copy/direct/copy comparison, including exact dense visibility results."""
import argparse,csv,json
from pathlib import Path
import numpy as np
from bvg_queue_qualification import compare,frame_metrics,load_run
from bvg_live_queue_audit import timings
from bvg_traversal_telemetry import read
from visual_guardian_report import digest
from bvg_chart_delta_audit import FILES

def capacity(cap,pixels,direct):
    with (cap/"queue_capacity.csv").open() as f: rows=list(csv.DictReader(f))
    if len(rows)!=1:raise ValueError("capacity row")
    r={k:int(v) for k,v in rows[0].items()};n=r["capacity"]
    expected=(8 if direct else 40)*pixels+36*n+2304*4+20
    if r["direct_input"]!=int(direct) or n!=(pixels+3)//4 or not 0<r["published"]==r["requested"]<=n or r["device_buffer_bytes"]!=expected:raise ValueError("capacity contract")
    r["total_gpu_payload_bytes"]=expected+32*pixels
    r["copy_bytes_per_frame"]=0 if direct else 32*pixels
    return r
def queue(cap,pixels):
    ids=np.fromfile(cap/"queue_ids.raw","<u4");r=np.fromfile(cap/"queue_result.raw","<u4").reshape(pixels,8)
    if ids.size<1 or ids[0]!=ids.size-1 or np.any(ids[1:]>=pixels) or np.unique(ids[1:]).size!=ids[0]:raise ValueError("queue indices")
    active=(r[:,3]>>16)==0x4251
    if not np.array_equal(np.flatnonzero(active),np.sort(ids[1:])) or np.any(r[~active]!=0) or np.any(r[:,7]>8):raise ValueError("queue publication")
    return r,active
def evaluate(root):
    root=Path(root);out={}
    for view,res,w,h in (("main","1080p",1920,1080),("side","720p",1280,720),("close","720p",1280,720)):
        paths=[root/f"v36_{view}_{mode}"/"capture" for mode in ("copy","direct","repeat")]
        rr=[load_run(p) for p in paths]
        if len({r["input_sha256"]["executable"] for r in rr})!=1 or len({r["input_sha256"]["manifest"] for r in rr})!=1:raise ValueError("same build")
        if rr[0]["command"][4:]!=rr[2]["command"][4:] or rr[0]["command"][4:]!=[x.replace("--bvg-live-queue-direct","--bvg-live-queue") for x in rr[1]["command"][4:]]:raise ValueError("policy")
        caps=[capacity(p,w*h,i==1) for i,p in enumerate(paths)]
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
        pairs={key:compare(paths[i],paths[j]) for key,i,j in (("copy_repeat",0,2),("copy_direct",0,1),("repeat_direct",2,1))}
        dense=bool(np.array_equal(q[0][0],q[1][0]) and np.array_equal(q[2][0],q[1][0]))
        out[view]={"passed":telemetry and dense and all(x["exact"] for x in pairs.values()),"telemetry_exact":telemetry,"dense_results_exact":dense,"comparisons":pairs,"resources":dict(zip(("copy","direct","repeat"),caps)),"frame_timings":{k:frame_metrics(p) for k,p in zip(("copy","direct","repeat"),paths)},"queue_timings":{k:timings(p) for k,p in zip(("copy","direct","repeat"),paths)},"peak_c":max(max(r["temperatures_c"]) for r in rr)}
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
