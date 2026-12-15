"""V45 paired frame accounting: diagnostic forward is not a consumer of deferred output."""
import argparse,csv,json
from pathlib import Path
import numpy as np
from bvg_queue_qualification import load_run,stats
from visual_guardian_report import digest
COLS={"geometry":("timing.csv","geometry_ns"),"resolve":("timing.csv","resolve_ns"),"forward_diagnostic":("timing.csv","forward_ns"),"queue":("queue_timing.csv","queue_ns"),"sun_visibility":("visibility.csv","visibility_ns"),"planar":("glass.csv","planar_ns"),"glass_raster":("glass.csv","raster_ns"),"glass_resolve":("glass.csv","resolve_ns"),"display":("display.csv","filmic_ns"),"axis":("axis.csv","assign_ns"),"emission":("emission.csv","raster_ns")}
def account(cap,deferred=False):
    cap=Path(cap);run=load_run(cap);files={}
    def read(name):
        if name not in files:
            with (cap/name).open() as f:files[name]=list(csv.DictReader(f))
            if [int(r["frame"]) for r in files[name]]!=list(range(80)):raise ValueError("coverage "+name)
        return files[name]
    if ("--bvg-diagnostic-forward-final" in run["command"])!=deferred:raise ValueError("forward policy")
    if any(read("readback.csv")[i]["mode"]!="none" for i in range(8,64)):raise ValueError("readback")
    if any(r["mode"]!="fused" or int(r["raster_ns"]) for r in read("emission.csv")):raise ValueError("emission double count")
    q={k:np.array([int(r[c]) for r in read(f)],dtype="f8")/1e6 for k,(f,c) in COLS.items()}
    fwd=q["forward_diagnostic"]
    if deferred:
        if np.any(fwd[:-1]!=0) or not fwd[-1]>0:raise ValueError("diagnostic schedule")
    elif np.any(fwd<=0):raise ValueError("missing diagnostic")
    if any(np.any(v<0) for v in q.values()):raise ValueError("negative timing")
    gpu=np.array([int(r["gpu_ns"]) for r in read("frame_timing.csv")],dtype="f8")/1e6
    summed=np.sum([v for k,v in q.items() if k!="forward_diagnostic"],axis=0)
    # Scope durations may overlap due to pipelined GPU execution. Residual is
    # a signed accounting difference, not a separately measured GPU pass.
    residual=gpu-summed-fwd
    def describe(v):return {"median_ms":float(np.median(v)),"p99_ms":float(np.percentile(v,99)),"min_ms":float(v.min()),"max_ms":float(v.max())}
    window=slice(8,64)
    return {"passes":{k:describe(v[window]) for k,v in q.items()},"whole":stats(gpu[window]),"paired_sum_render":stats(summed[window]),"sum_pass_medians":sum(float(np.median(v[window])) for k,v in q.items() if k!="forward_diagnostic"),"whole_minus_forward_estimate":stats((gpu-fwd)[window]),"signed_residual":describe(residual[window]),"forward_frames":np.flatnonzero(fwd>0).tolist(),"even_odd_whole_median_ms":[float(np.median(gpu[8+p:64:2])) for p in (0,1)],"hashes":{f:digest(cap/f) for f in files}}
def evaluate(root):
    root=Path(root);return {v:account(root/f"v44_{v}_vector/capture") for v in ("main","side","close")}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root");p.add_argument("output");a=p.parse_args();r=evaluate(a.root)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    for k,v in r.items():print(k,"whole",v["whole"]["median_ms"],"sum",v["sum_pass_medians"],"forward",v["passes"]["forward_diagnostic"]["median_ms"],"estimated render",v["whole_minus_forward_estimate"]["median_ms"],"residual",v["signed_residual"],"passes",[(k,round(x["median_ms"],4)) for k,x in v["passes"].items()])
