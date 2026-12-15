"""V33/V34: strict A/B/A comparison, bounded capacity, and whole-command GPU timings."""
import argparse,csv,json
from pathlib import Path
import numpy as np
from visual_guardian_report import digest
from bvg_live_queue_audit import audit,compare_hdr
from bvg_chart_delta_audit import FILES

def load_run(cap):
    r=json.loads((cap.parent/"run.json").read_text())
    if r["status"]!="CAPTURED_UNGATED":raise ValueError("incomplete capture")
    return r
def stats(v):
    v=np.asarray(v,dtype="f8")
    if len(v)<8 or not np.isfinite(v).all() or np.any(v<=0):raise ValueError("invalid samples")
    return dict(n=len(v),median_ms=float(np.median(v)),p95_ms=float(np.percentile(v,95)),p99_ms=float(np.percentile(v,99)),max_ms=float(v.max()))
def frame_metrics(cap):
    with (cap/"frame_timing.csv").open() as f: rows=list(csv.DictReader(f))
    with (cap/"readback.csv").open() as f: copies=list(csv.DictReader(f))
    for data in (rows,copies):
        if [int(r["frame"]) for r in data]!=list(range(80)):raise ValueError("frame coverage")
    # Same 56 non-readback frames in every capture; retain all their spikes.
    chosen=[i for i in range(8,64) if copies[i]["mode"]=="none"]
    if chosen!=list(range(8,64)):raise ValueError("unexpected readback")
    return {k:stats([int(rows[i][col])/1e6 for i in chosen]) for k,col in (("gpu","gpu_ns"),("record_cpu","record_cpu_ns"),("submit_wait_cpu","submit_wait_cpu_ns"))}
def capacity(cap,pixels):
    with (cap/"queue_capacity.csv").open() as f: rows=list(csv.DictReader(f))
    if len(rows)!=1:raise ValueError("capacity evidence")
    d={k:int(v) for k,v in rows[0].items()};c=d["capacity"];n=d["requested"];p=d["published"]
    if not 0<c<=pixels or not 0<=n<=pixels or p!=(n if n<=c else 0):raise ValueError("capacity contract")
    expected=40*pixels+36*c+2304*4+20 # pos+norm+key+map, records+indices, hist, 2 ids header+args
    if d["device_buffer_bytes"]!=expected:raise ValueError("buffer accounting")
    d["total_gpu_payload_bytes"]=expected+32*pixels # receiver textures
    d["v32_gpu_payload_bytes"]=104*pixels+2304*4+16
    return d
def compare(a,b):
    if load_run(a)["input_sha256"]!=load_run(b)["input_sha256"]:raise ValueError("build mismatch")
    files=(*FILES,"cluster_words.raw","plane3.raw","glass_hdr.raw","planar.raw","display.raw")
    diff={}
    for folder in ("motion","temporal"):
        x=sorted(str(p.relative_to(a)) for p in (a/folder).glob("*.raw"))
        if len(x)!=(48 if folder=="motion" else 32) or x!=sorted(str(p.relative_to(b)) for p in (b/folder).glob("*.raw")):raise ValueError("intermediate coverage")
        files+=tuple(x)
    for f in files:
        if digest(a/f)!=digest(b/f):
            diff[f]=compare_hdr(a/f,b/f) if f.endswith("_hdr.raw") or f in ("plane3.raw","planar.raw","glass_hdr.raw") else {"exact":False}
    return {"files":len(files),"exact":not diff,"differences":diff}
def evaluate(root):
    root=Path(root);reports={}
    for view,res,pixels in (("main","1080p",2073600),("side","720p",921600),("close","720p",921600)):
        a,b,c=[root/f"v34_{view}_{mode}"/"capture" for mode in ("reference","queue","repeat")]
        cap=capacity(b,pixels)
        if cap["capacity"]!=(pixels+3)//4 or not cap["published"]:raise ValueError("unexpected fallback")
        r1=audit(root,view,res,a,b);r2=audit(root,view,res,c,b)
        reports[view]={"baseline_repeat":compare(a,c),"first_vs_queue":r1,"repeat_vs_queue":r2,"capacity":cap,"frames":{mode:frame_metrics(p) for mode,p in (("reference",a),("queue",b),("repeat",c))}}
    a=root/"v34_side_reference"/"capture";b=root/"v34_side_overflow"/"capture";cap=capacity(b,921600)
    if cap["requested"]<=cap["capacity"] or cap["published"] or cap["capacity"]!=9216:raise ValueError("overflow not exercised")
    if not np.array_equal(np.fromfile(b/"queue_ids.raw","<u4"),[0]) or np.any(np.fromfile(b/"queue_result.raw","<u4")):raise ValueError("overflow publication")
    return {"views":reports,"overflow":{"capacity":cap,"comparison":compare(a,b),"frames":frame_metrics(b)}}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root",type=Path);p.add_argument("output",type=Path);a=p.parse_args()
    r=evaluate(a.root)
    with a.output.open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    for v,m in r["views"].items():
        print(v,"A/A",m["baseline_repeat"]["exact"],"A/B",m["first_vs_queue"]["passed"],"A2/B",m["repeat_vs_queue"]["passed"],"capacity",m["capacity"],"frames",m["frames"])
    print("overflow",r["overflow"])
