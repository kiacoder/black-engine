"""V47: preserve all non-readback frames; distinguish common scaling from isolated pass spikes."""
import argparse,csv,json
from pathlib import Path
import numpy as np
from bvg_frame_budget_audit import COLS,account
from bvg_queue_qualification import load_run
def audit(cap):
    cap=Path(cap);a=account(cap,True)
    def col(file,key):
        with (cap/file).open() as f:r=list(csv.DictReader(f))
        if [int(x["frame"]) for x in r]!=list(range(80)):raise ValueError("coverage")
        return np.array([int(x[key]) for x in r],dtype="f8")/1e6
    frame=col("frame_timing.csv","gpu_ns");window=np.arange(8,64)
    tail=window[frame[window]>8.333333333];good=window[frame[window]<=8.333333333]
    if not len(tail) or not len(good):raise ValueError("need both tail and good frames")
    result={}
    for k,(f,c) in COLS.items():
        if k in ("emission","forward_diagnostic"):continue
        v=col(f,c);slow=float(np.median(v[tail]));fast=float(np.median(v[good]))
        if fast<=0:raise ValueError("invalid pass")
        result[k]={"slow_median_ms":slow,"good_median_ms":fast,"ratio":slow/fast,
                   "pearson_to_whole":float(np.corrcoef(v[window],frame[window])[0,1])}
    return {"tail_frames":tail.tolist(),"good_count":len(good),"tail_count":len(tail),"tail_fraction":len(tail)/len(window),
      "slow_whole_median_ms":float(np.median(frame[tail])),"good_whole_median_ms":float(np.median(frame[good])),
      "passes":result,"account":a,"limitations":["Group selection by whole-frame budget is diagnostic, not a filtered performance qualification.","Coordinated pass scaling is compatible with GPU clocks/power state, not proof; no synchronized clock counters in archived captures."]}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("capture");p.add_argument("output");a=p.parse_args();r=audit(a.capture)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    print("tail",r["tail_frames"],"whole slow/good",r["slow_whole_median_ms"],r["good_whole_median_ms"])
    print([(k,round(v["ratio"],3),round(v["pearson_to_whole"],3)) for k,v in r["passes"].items()])
