"""V31/V32 capture audit: same-build inputs, queue integrity and HDR equality."""
import argparse,csv,json
from pathlib import Path
import numpy as np
from visual_guardian_report import digest
from bvg_traversal_telemetry import read
from bvg_chart_delta_audit import FILES

def timings(cap):
    def column(file,key):
        with (cap/file).open() as f:
            rows=list(csv.DictReader(f))
        if [int(r["frame"]) for r in rows]!=list(range(80)):raise ValueError("timing coverage")
        v=np.array([int(r[key]) for r in rows],dtype="f8")/1e6
        if not np.all(v>0):raise ValueError("invalid timestamps")
        return v
    r=column("timing.csv","resolve_ns")
    q=column("queue_timing.csv","queue_ns") if (cap/"queue_timing.csv").exists() else np.zeros(80)
    return {k:dict(median_ms=float(np.median(v[8:])),p99_ms=float(np.percentile(v[8:],99))) for k,v in (("resolve",r),("queue",q),("combined",r+q))}

def compare_hdr(a,b):
    x=np.fromfile(a,"<f4").reshape(-1,4);y=np.fromfile(b,"<f4").reshape(-1,4)
    if x.shape!=y.shape or not x.size or not np.isfinite(x).all() or not np.isfinite(y).all():raise ValueError("HDR invalid")
    if digest(a)==digest(b):return {"exact":True,"changed_pixels":0,"max_abs":0.0}
    return {"exact":False,"changed_pixels":int(np.any(x.view("u4")!=y.view("u4"),axis=1).sum()),"max_abs":float(np.max(np.abs(x.astype("f8")-y)))}

def audit(root,view,res,reference,candidate):
    w,h=(1920,1080) if res=="1080p" else (1280,720)
    ref,cap=Path(reference),Path(candidate)
    rr,cr=[json.loads((x.parent/"run.json").read_text()) for x in (ref,cap)]
    if rr["status"]!="CAPTURED_UNGATED" or cr["status"]!="CAPTURED_UNGATED" or rr["input_sha256"]!=cr["input_sha256"]:raise ValueError("same-build capture required")
    if rr["command"][4:]!=[x for x in cr["command"][4:] if x!="--bvg-live-queue"] or "--bvg-live-queue" not in cr["command"]:raise ValueError("capture policy mismatch")
    inputs=(*FILES,"cluster_words.raw")
    mismatch=[x for x in inputs if digest(ref/x)!=digest(cap/x)]
    if mismatch:raise ValueError("unmatched inputs "+str(mismatch))
    q=np.fromfile(cap/"queue_ids.raw","<u4")
    r=np.fromfile(cap/"queue_result.raw","<u4").reshape(h*w,8)
    if len(q)<1 or q[0]!=len(q)-1 or np.any(q[1:]>=h*w) or len(np.unique(q[1:]))!=len(q)-1:raise ValueError("queue permutation")
    valid=(r[:,3]>>16)==0x4251
    if not np.array_equal(np.flatnonzero(valid),np.sort(q[1:])) or np.any(r[~valid]!=0):raise ValueError("publication")
    active=r[valid]
    if np.any(active[:,7]>8) or not np.isfinite(active[:,[0,1,2,4,5,6]].view("<f4")).all():raise ValueError("result bounds")
    stem=f"v27_trace_{view}_{res}"
    old=Path(root)/(stem+"_on")/"capture"
    proof=json.loads((Path(root)/(stem+"_audit")/"report.json").read_text())
    if not proof["passed"] or digest(old/"traversal.raw")!=proof["fine_trace_sha256"]:raise ValueError("trace provenance")
    if any(digest(old/f)!=digest(cap/f) for f in inputs):raise ValueError("archived trace inputs differ")
    t,_,_=read(old,w,h,"on")
    membership=np.array_equal(valid,t["calls"].ravel()>0)
    calls=np.array_equal(r[:,7],t["calls"].ravel())
    blocked=np.zeros(h*w,"u4");exhausted=blocked.copy()
    for k in range(8):
        states=(r[:,3]>>(2*k))&3
        blocked+=states==1;exhausted+=states==2
    states_match=np.array_equal(blocked,t["blocked"].ravel()) and np.array_equal(exhausted,t["exhausted"].ravel())
    hdr={f:compare_hdr(ref/f,cap/f) for f in ("plane3.raw","glass_hdr.raw","planar.raw")}
    display=digest(ref/"display.raw")==digest(cap/"display.raw")
    intermediate={}
    for folder in ("temporal","motion"):
        files=sorted(x.name for x in (ref/folder).glob("*.raw"))
        if not files or files!=sorted(x.name for x in (cap/folder).glob("*.raw")):raise ValueError("intermediate coverage")
        different=[f for f in files if digest(ref/folder/f)!=digest(cap/folder/f)]
        intermediate[folder]={"files":len(files),"different":different}
    result={"view":view,"resolution":res,"queue_count":int(q[0]),"membership_exact":bool(membership),"call_counts_exact":bool(calls),"blocked_exhausted_exact":bool(states_match),"matched_inputs":{f:digest(ref/f) for f in inputs},"hdr":hdr,"display_exact":display,"intermediate":intermediate,"reference_timing":timings(ref),"candidate_timing":timings(cap),"peak_c":max(rr["temperatures_c"]+cr["temperatures_c"])}
    result["passed"]=bool(membership and calls and states_match and display and all(v["exact"] for v in hdr.values()) and not any(v["different"] for v in intermediate.values()))
    return result

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("root",type=Path);p.add_argument("view",choices=("main","side","close"));p.add_argument("resolution",choices=("720p","1080p"))
    for k in ("reference","candidate","output"):p.add_argument(k,type=Path)
    a=p.parse_args();r=audit(a.root,a.view,a.resolution,a.reference,a.candidate)
    with a.output.open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    print(json.dumps({k:v for k,v in r.items() if k!="matched_inputs"},indent=2))
    raise SystemExit(0 if r["passed"] else 1)
