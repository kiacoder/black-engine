"""V39 nested timestamp diagnostic. These scopes include transitions and scheduling.
Not hardware bandwidth counters or exclusive GPU execution measurements."""
import argparse,csv,json
from pathlib import Path
import numpy as np
from bvg_queue_qualification import stats,frame_metrics,load_run
from visual_guardian_report import digest
STAGES=("reset","classify","prefix","scatter","trace")
def profile(cap):
    cap=Path(cap);run=load_run(cap)
    if "--bvg-queue-profile" not in run["command"]:raise ValueError("unprofiled capture")
    def read(name):
        with (cap/name).open() as f: rows=list(csv.DictReader(f))
        if [int(r["frame"]) for r in rows]!=list(range(80)):raise ValueError("frame coverage")
        return rows
    rows=read("queue_stages.csv");outer=read("queue_timing.csv");readback=read("readback.csv")
    if any(readback[i]["mode"]!="none" for i in range(8,64)):raise ValueError("unexpected readback")
    q=np.array([[int(rows[i][k+"_ns"]) for k in STAGES] for i in range(8,64)],dtype="f8")
    o=np.array([int(outer[i]["queue_ns"]) for i in range(8,64)],dtype="f8")
    if np.any(q<=0) or np.any(o<=0) or np.any(q>o[:,None]):raise ValueError("invalid scope times")
    total=q.sum(1)
    return {"stages":{k:stats(q[:,i]/1e6) for i,k in enumerate(STAGES)},
            "outer":stats(o/1e6),"stage_sum":stats(total/1e6),
            "median_trace_share_of_stage_sum":float(np.median(q[:,-1]/total)),
            "outer_minus_stage_sum_ns":{"median":float(np.median(o-total)),"min":float((o-total).min()),"max":float((o-total).max())},
            "whole":frame_metrics(cap),"hashes":{f:digest(cap/f) for f in ("queue_stages.csv","queue_timing.csv","queue_capacity.csv","queue_result.raw")},"input_sha256":run["input_sha256"]}
def evaluate(root):
    root=Path(root);return {v:profile(root/f"v39_{v}_profile"/"capture") for v in ("main","side","close")}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root");p.add_argument("output");a=p.parse_args()
    r=evaluate(a.root)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    for k,v in r.items():print(k,[(s,round(t["median_ms"],4)) for s,t in v["stages"].items()],"trace share",v["median_trace_share_of_stage_sum"],"outer",v["outer"])
