"""Read diagnostic per-fragment GPU traversal counters, never normal HDR.

Spatial groups approximate workload imbalance, not hardware subgroup lanes.
Shader instrumentation can change compiler scheduling and timing.
"""
import argparse,json
from pathlib import Path
import numpy as np
from PIL import Image
from visual_guardian_report import digest
from bvg_chart_delta_audit import FILES

def decode(raw):
    a=np.asarray(raw)
    if a.ndim!=3 or a.shape[-1]!=4 or not np.isfinite(a).all() or np.any(a<0) or np.any(a!=np.floor(a)) or np.any(a[...,3]>=2**24):raise ValueError("counter encoding")
    a=a.astype("u4")
    full,cached,tri,flags=np.moveaxis(a,-1,0)
    calls,fullcalls,exhausted,blocked,cert,path=[(flags>>s)&15 for s in (0,4,8,12,16,20)]
    if np.any(full+cached>8192) or np.any(tri>8192) or np.any(path>4) or np.any(calls+cert>8) or np.any(fullcalls>calls) or np.any(exhausted+blocked>calls):raise ValueError("counter bounds")
    if np.any((path!=4)&(full+cached+tri+calls+fullcalls+exhausted+blocked+cert!=0)) or np.any((fullcalls==0)&(full>0)) or np.any((calls==fullcalls)&(cached>0)):raise ValueError("path accounting")
    return dict(full=full,cached=cached,triangles=tri,calls=calls,full_calls=fullcalls,exhausted=exhausted,blocked=blocked,certified=cert,path=path)

def stats(x,sel):
    v=x[sel]
    if not len(v):return dict(sum=0,median=None,p95=None,p99=None,max=None)
    return dict(sum=int(v.sum(dtype="u8")),median=float(np.median(v)),p95=float(np.percentile(v,95)),p99=float(np.percentile(v,99)),max=int(v.max()))

def imbalance(x):
    h,w=x.shape
    # 2x2 quads and 8x4 screen tiles, not claimed hardware warp topology.
    r={}
    for a,b in ((2,2),(4,8)):
        t=x[:h//a*a,:w//b*b].reshape(h//a,a,w//b,b).transpose(0,2,1,3)
        peak=t.max(axis=(2,3));total=t.sum(axis=(2,3),dtype="u8")
        active=peak>0
        capacity=peak[active].sum(dtype="u8")*a*b
        r[f"{b}x{a}"]=dict(active_tiles=int(active.sum()),uniform_nonzero_tiles=int((active&(total==peak*a*b)).sum()),proxy_utilization=float(total[active].sum(dtype="u8")/capacity) if capacity else None)
    return r

def read(cap,w,h,mode):
    cap=Path(cap);r=json.loads((cap.parent/"run.json").read_text())
    if r["status"]!="TRAVERSAL_TELEMETRY" or "--bvg-traversal-telemetry" not in r["command"] or f"--bvg-fallback-fine-{mode}" not in r["command"] or (cap/"plane3.raw").exists():raise ValueError("not a traversal capture")
    raw=np.fromfile(cap/"traversal.raw","<f4").reshape(h,w,4)
    t=decode(raw);camera=np.fromfile(cap/"camera.raw","<f4").reshape(48,4)
    if camera[46,0]!=(3 if mode=="reference" else 1) or camera[46,3]!=3:raise ValueError("camera policy")
    return t,camera,r

def evaluate(reference,candidate,original,resolution,output):
    ref,cap,orig,out=map(Path,(reference,candidate,original,output))
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    a,ca,ra=read(ref,w,h,"reference");b,cb,rb=read(cap,w,h,"on")
    ca[46,0]=1
    if not np.array_equal(ca,cb) or not np.array_equal(cb,np.fromfile(orig/"camera.raw","<f4").reshape(48,4)) or ra["input_sha256"]!=rb["input_sha256"]:raise ValueError("capture provenance")
    hashes={f:digest(ref/f) for f in FILES if f!="camera.raw"}
    for f,v in hashes.items():
        if digest(cap/f)!=v or digest(orig/f)!=v:raise ValueError("input mismatch "+f)
    d=np.fromfile(ref/"plane2.raw","<f4").reshape(h,w)
    if np.any((d>=1)&(a["path"]!=0)) or np.any((d>=1)&(b["path"]!=0)):raise ValueError("sky path")
    results={}
    for label,t in (("reference",a),("fine",b)):
        sel=t["path"]==4;nodes=t["full"]+t["cached"]
        results[label]={"paths":{str(i):int((t["path"]==i).sum()) for i in range(5)},"counts":{k:stats(v,sel) for k,v in t.items() if k!="path"},
                        "exhausted_pixels":int((t["exhausted"]>0).sum()),"full_bvh_pixels":int((t["full_calls"]>0).sum()),
                        "node_imbalance":imbalance(nodes),"triangle_imbalance":imbalance(t["triangles"])}
    changes={k:int((a[k]!=b[k]).sum()) for k in ("path","calls","full_calls","exhausted","blocked","certified")}
    outside=int(((a["path"]!=4)&((a["full"]!=b["full"])|(a["cached"]!=b["cached"])|(a["triangles"]!=b["triangles"]))).sum())
    increased={k:int((b[k]>a[k]).sum()) for k in ("full","cached","triangles")}
    passed=not any(changes.values()) and not outside and not any(increased.values())
    out.mkdir(parents=True,exist_ok=False)
    for label,t in (("reference",a),("fine",b)):
        for k in ("full","cached","triangles","exhausted"):
            z=t[k]
            # Log visualization of count distribution, scale fixed by budget.
            im=np.rint(np.log1p(z)/np.log1p(8192)*255).astype("u1") if k!="exhausted" else (z>0).astype("u1")*255
            Image.fromarray(im).save(out/f"{label}_{k}.png")
    report={"scope":__doc__.strip(),"resolution":resolution,"matched_inputs":hashes,"results":results,"state_changes":changes,"outside_changes":outside,"increased_counter_pixels":increased,"passed":passed,"reference_trace_sha256":digest(ref/"traversal.raw"),"fine_trace_sha256":digest(cap/"traversal.raw")}
    with (out/"report.json").open("x",encoding="utf-8") as f:json.dump(report,f,indent=2,allow_nan=False)
    return report

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("reference","candidate","original"):p.add_argument(k,type=Path)
    p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--output",type=Path,required=True);a=p.parse_args()
    r=evaluate(a.reference,a.candidate,a.original,a.resolution,a.output)
    print(json.dumps({k:v for k,v in r.items() if k!="matched_inputs"},indent=2));raise SystemExit(0 if r["passed"] else 1)
