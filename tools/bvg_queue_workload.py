"""Offline sparse GI queue workload model; no hardware timing or occupancy claims."""
import argparse
import json
from pathlib import Path
import numpy as np
from bvg_traversal_telemetry import read
from visual_guardian_report import digest

def slots(values, width=32):
    v=np.asarray(values,dtype=np.uint64).ravel()
    if width<=0: raise ValueError("width")
    if not len(v): return 0
    v=np.pad(v,(0,(-len(v))%width))
    return int(v.reshape(-1,width).max(axis=1).sum(dtype=np.uint64))*width

def raster_slots(values):
    a=np.asarray(values,dtype=np.uint64)
    h,w=a.shape
    a=np.pad(a,((0,(-h)%4),(0,(-w)%8)))
    return int(a.reshape(a.shape[0]//4,4,a.shape[1]//8,8).max(axis=(1,3)).sum(dtype=np.uint64))*32

def model(t):
    path=t["path"]==4
    active=t["calls"]>0
    if np.any(active & ~path): raise ValueError("invalid active path")
    h,w=path.shape
    n=int(active.sum())
    # Queue order is deterministic row-major; ideal ordering is an unattainable
    # workload-only lower bound unless classification cost is accounted for.
    r={"pixels":h*w,"fallback_pixels":int(path.sum()),"traced_pixels":n,
       "queue_index_bytes":4*n,"queue_capacity_bytes_worst_case":4*h*w,
       "metrics":{}}
    for key,v in (("nodes",t["full"].astype("u8")+t["cached"]),
                  ("triangles",t["triangles"]),("calls",t["calls"])):
        if np.any((v>0)&~active): raise ValueError("work outside queue")
        q=v[active]
        raster=raster_slots(v)
        compact=slots(q)
        ideal=slots(np.sort(q)[::-1])
        work=int(q.sum(dtype=np.uint64))
        r["metrics"][key]={"work":work,"raster_8x4_slots":raster,
            "compact_row_major_32_slots":compact,"ideal_sorted_32_slots":ideal,
            "compact_vs_raster_ratio":compact/raster if raster else None,
            "raster_efficiency":work/raster if raster else None,
            "compact_efficiency":work/compact if compact else None}
    return r

def evaluate(root):
    root=Path(root)
    result={}
    for view,res in (("main","1080p"),("side","720p"),("close","720p")):
        w,h=(1920,1080) if res=="1080p" else (1280,720)
        stem=f"v27_trace_{view}_{res}"
        audit=json.loads((root/(stem+"_audit")/"report.json").read_text())
        if not audit["passed"]: raise ValueError("unqualified trace "+stem)
        result[view]={}
        for mode,hashkey in (("reference","reference_trace_sha256"),("on","fine_trace_sha256")):
            cap=root/(stem+"_"+mode)/"capture"
            if digest(cap/"traversal.raw")!=audit[hashkey]: raise ValueError("trace hash "+stem)
            t,_,_=read(cap,w,h,mode)
            result[view][mode]=model(t)
    return {"scope":__doc__,"limitations":["8x4 raster tiles are not measured hardware warps",
      "Independent maxima do not model simultaneous instruction execution",
      "Excludes queue generation, barriers, memory traffic, register use and resolve cost",
      "Archived instrumented shader counters, not a native compute implementation"],"views":result}

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("root",type=Path);p.add_argument("--output",type=Path,required=True)
    a=p.parse_args();r=evaluate(a.root)
    with a.output.open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    for view,modes in r["views"].items():
        for mode,m in modes.items():
            print(view,mode,"queued",m["traced_pixels"],"/",m["pixels"],
                "node ratio",m["metrics"]["nodes"]["compact_vs_raster_ratio"],
                "triangle ratio",m["metrics"]["triangles"]["compact_vs_raster_ratio"])
