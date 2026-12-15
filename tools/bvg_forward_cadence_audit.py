"""V46: independently qualify deferring the unused forward diagnostic, not renderer speedup."""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_queue_qualification import compare,frame_metrics,load_run
from bvg_compact_queue_audit import resources
from bvg_direct_queue_audit import queue
from bvg_frame_budget_audit import account
from bvg_traversal_telemetry import read
from bvg_chart_delta_audit import FILES
from visual_guardian_report import digest
def evaluate(root):
    root=Path(root);out={}
    proof=json.loads((root/"v43_geometry_vector_audit.json").read_text())
    geometry=proof["layout"]["geometry_prefix_bytes"]
    for view,res,w,h in (("main","1080p",1920,1080),("side","720p",1280,720),("close","720p",1280,720)):
        modes=("full","final","repeat")
        paths=[root/f"v46_{view}_{mode}/capture" for mode in modes]
        rr=[load_run(p) for p in paths]
        if len({json.dumps(x["input_sha256"],sort_keys=True) for x in rr})!=1:raise ValueError("same build")
        if rr[0]["command"][4:]!=rr[2]["command"][4:] or rr[0]["command"][4:]!=[x for x in rr[1]["command"][4:] if x!="--bvg-diagnostic-forward-final"]:raise ValueError("policy")
        caps=[resources(p,w*h,True) for p in paths]
        if any(int((p/"queue_vector_geometry.txt").read_text())!=geometry for p in paths) or caps[0]!=caps[1] or caps[0]!=caps[2]:raise ValueError("allocation regression")
        q=[queue(p,w*h) for p in paths]
        if any(c["published"]!=int(a.sum()) for c,(_,a) in zip(caps,q)):raise ValueError("capacity accounting")
        old=root/f"v27_trace_{view}_{res}_on/capture"
        audit=json.loads((root/f"v27_trace_{view}_{res}_audit/report.json").read_text())
        if not audit["passed"] or digest(old/"traversal.raw")!=audit["fine_trace_sha256"]:raise ValueError("trace provenance")
        if any(digest(old/f)!=digest(paths[1]/f) for f in (*FILES,"cluster_words.raw")):raise ValueError("trace inputs")
        t,_,_=read(old,w,h,"on")
        states=q[1][0][:,3];blocked=np.zeros(w*h,"u4");exhausted=blocked.copy()
        for k in range(8):
            v=(states>>(2*k))&3;blocked+=v==1;exhausted+=v==2
        telemetry=bool(np.array_equal(q[1][1],t["calls"].ravel()>0) and np.array_equal(q[1][0][:,7],t["calls"].ravel()) and np.array_equal(blocked,t["blocked"].ravel()) and np.array_equal(exhausted,t["exhausted"].ravel()))
        pairs={}
        for key,i,j in (("full_repeat",0,2),("full_final",0,1),("repeat_final",2,1)):
            a,b=paths[i],paths[j];p=compare(a,b)
            # Original 96-file comparison intentionally omitted forward plane4.
            # V46 must independently prove its final-frame contents are intact.
            p["forward_reference_exact"]=digest(a/"plane4.raw")==digest(b/"plane4.raw")
            p["files"]+=1;p["exact"]=p["exact"] and p["forward_reference_exact"]
            pairs[key]=p
        dense=bool(np.array_equal(q[0][0],q[1][0]) and np.array_equal(q[2][0],q[1][0]))
        accounts={m:account(p,m=="final") for m,p in zip(modes,paths)}
        out[view]={"passed":telemetry and dense and all(x["exact"] for x in pairs.values()),"telemetry_exact":telemetry,"dense_results_exact":dense,"comparisons":pairs,"resources":dict(zip(modes,caps)),"accounts":accounts,"frame_timings":{k:frame_metrics(p) for k,p in zip(modes,paths)},"peak_c":max(max(r["temperatures_c"]) for r in rr)}
    return out
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root");p.add_argument("output");a=p.parse_args();r=evaluate(a.root)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    for k,v in r.items():
        print(k,"pass",v["passed"],"whole",[(m,x["whole"]) for m,x in v["accounts"].items()],"deferred estimates",[(m,x["whole_minus_forward_estimate"]["median_ms"]) for m,x in v["accounts"].items()],"render pass sums",[(m,x["sum_pass_medians"]) for m,x in v["accounts"].items()])
    raise SystemExit(0 if all(v["passed"] for v in r.values()) else 1)
