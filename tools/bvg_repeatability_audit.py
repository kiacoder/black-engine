"""V51/V52: same-build repeated baselines, bracketing candidates, exact capture equality."""
import argparse,csv,json
from pathlib import Path
import numpy as np
from bvg_queue_qualification import compare,frame_metrics,load_run,stats
from bvg_compact_queue_audit import resources
from bvg_direct_queue_audit import queue
from bvg_frame_budget_audit import account
from bvg_traversal_telemetry import read
from bvg_chart_delta_audit import FILES
from visual_guardian_report import digest
MODES={"main":("a1","b1","a2","b2","a3","a4"),"side":("a1","b1","a2"),"close":("a1","b1","a2")}
def load_samples(p,col="gpu_ns",file="frame_timing.csv"):
    with (p/file).open() as f:r=list(csv.DictReader(f))
    if [int(x["frame"]) for x in r]!=list(range(80)):raise ValueError("coverage")
    return np.array([int(x[col])/1e6 for x in r[8:64]],dtype="f8")
def envelope(paths,col="gpu_ns",file="frame_timing.csv"):
    values=[load_samples(p,col,file) for p in paths]
    ms=[float(np.median(v)) for v in values];tails=[float(np.percentile(v,99)) for v in values]
    return {"runs":len(values),"pooled":stats(np.concatenate(values)),"run_medians_ms":ms,"median_of_run_medians_ms":float(np.median(ms)),"run_median_range_ms":[min(ms),max(ms)],"run_p99_ms":tails,"run_p99_range_ms":[min(tails),max(tails)],"run_median_mad_ms":float(np.median(np.abs(ms-np.median(ms)))),"budget_exceedances":int((np.concatenate(values)>8.333333333).sum())}
def pair(a,b):
    p=compare(a,b);p["forward_reference_exact"]=digest(a/"plane4.raw")==digest(b/"plane4.raw")
    p["files"]+=1;p["exact"]=p["exact"] and p["forward_reference_exact"]
    return p
def evaluate(root):
    root=Path(root);out={}
    schedule=json.loads((root/"v51_v52_schedule.json").read_text())
    expected=[(v,m) for v,ms in MODES.items() for m in ms]
    if [(r["view"],r["mode"]) for r in schedule["runs"]]!=expected or any(r.get("exit_code")!=0 or not 0<=r["preflight"]["temperature_c"]<=65 or not 0<=r["preflight"]["utilization_pct"]<=25 for r in schedule["runs"]):raise ValueError("schedule/preflight")
    geometry=json.loads((root/"v43_geometry_vector_audit.json").read_text())["layout"]["geometry_prefix_bytes"]
    for view,res,w,h in (("main","1080p",1920,1080),("side","720p",1280,720),("close","720p",1280,720)):
        modes=MODES[view];paths={m:root/f"v52_{view}_{m}/capture" for m in modes}
        runs={m:load_run(p) for m,p in paths.items()}
        if len({json.dumps(x["input_sha256"],sort_keys=True) for x in runs.values()})!=1:raise ValueError("same build")
        cmd=runs["a1"]["command"][4:]
        for m,r in runs.items():
            c=r["command"][4:]
            if ("--bvg-planar-empty" in c)!=m.startswith("b") or [x for x in c if x!="--bvg-planar-empty"]!=cmd:raise ValueError("policy")
        caps={m:resources(p,w*h,True) for m,p in paths.items()}
        if any(int((p/"queue_vector_geometry.txt").read_text())!=geometry for p in paths.values()) or any(c!=caps["a1"] for c in caps.values()):raise ValueError("allocation regression")
        dense={m:digest(p/"queue_result.raw") for m,p in paths.items()}
        same_dense=len(set(dense.values()))==1
        q,valid=queue(paths["a1"],w*h)
        if int(valid.sum())!=caps["a1"]["published"]:raise ValueError("capacity")
        for m,p in paths.items():
            if m=="a1":continue
            candidate,active=queue(p,w*h)
            if int(active.sum())!=caps[m]["published"] or not np.array_equal(active,valid) or not np.array_equal(candidate,q):same_dense=False
            del candidate,active
        old=root/f"v27_trace_{view}_{res}_on/capture"
        proof=json.loads((root/f"v27_trace_{view}_{res}_audit/report.json").read_text())
        if not proof["passed"] or digest(old/"traversal.raw")!=proof["fine_trace_sha256"]:raise ValueError("trace provenance")
        if any(digest(old/f)!=digest(paths["a1"]/f) for f in (*FILES,"cluster_words.raw")):raise ValueError("trace inputs")
        t,_,_=read(old,w,h,"on")
        states=q[:,3];blocked=np.zeros(w*h,"u4");exhausted=blocked.copy()
        for k in range(8):
            v=(states>>(2*k))&3;blocked+=v==1;exhausted+=v==2
        telemetry=bool(np.array_equal(valid,t["calls"].ravel()>0) and np.array_equal(q[:,7],t["calls"].ravel()) and np.array_equal(blocked,t["blocked"].ravel()) and np.array_equal(exhausted,t["exhausted"].ravel()))
        pairs={f"a1_{m}":pair(paths["a1"],paths[m]) for m in modes[1:]}
        for i,m in enumerate(modes):
            if m.startswith("b"):pairs[f"{m}_{modes[i+1]}"]=pair(paths[m],paths[modes[i+1]])
        accounts={m:account(p,True) for m,p in paths.items()}
        aa=[p for m,p in paths.items() if m.startswith("a")];bb=[p for m,p in paths.items() if m.startswith("b")]
        brackets={}
        for i,m in enumerate(modes):
            if not m.startswith("b"):continue
            neighbors=(modes[i-1],modes[i+1])
            v=accounts[m]["whole"];planar=accounts[m]["passes"]["planar"]
            brackets[m]={"neighbors":neighbors,"whole_median_faster_than_both":all(v["median_ms"]<accounts[n]["whole"]["median_ms"] for n in neighbors),"whole_p99_no_regression":all(v["p99_ms"]<=accounts[n]["whole"]["p99_ms"] for n in neighbors),"planar_median_faster_than_both":all(planar["median_ms"]<accounts[n]["passes"]["planar"]["median_ms"] for n in neighbors)}
        out[view]={"passed":same_dense and telemetry and all(x["exact"] for x in pairs.values()),"dense_exact":same_dense,"telemetry_exact":telemetry,"comparisons":pairs,"accounts":accounts,"baseline_whole":envelope(aa),"candidate_whole":envelope(bb),"baseline_planar":envelope(aa,"planar_ns","glass.csv"),"candidate_planar":envelope(bb,"planar_ns","glass.csv"),"brackets":brackets,"peak_c":max(max(r["temperatures_c"]) for r in runs.values())}
    return out
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root");p.add_argument("output");a=p.parse_args();r=evaluate(a.root)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    for k,v in r.items():
        print(k,"pass",v["passed"],"whole base",v["baseline_whole"],"candidate",v["candidate_whole"],"planar base",v["baseline_planar"]["run_medians_ms"],"candidate",v["candidate_planar"]["run_medians_ms"],"brackets",v["brackets"])
    raise SystemExit(0 if all(v["passed"] for v in r.values()) else 1)
