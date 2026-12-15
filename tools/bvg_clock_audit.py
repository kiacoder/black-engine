"""V49: correlate sampled driver clocks with wall-clock submission intervals, not per-frame counters."""
import argparse,csv,datetime,json
from pathlib import Path
import numpy as np
from bvg_frame_budget_audit import account
from bvg_queue_qualification import load_run
from visual_guardian_report import digest
def evaluate(cap):
    cap=Path(cap);run=load_run(cap);a=account(cap,True)
    if run.get("clock_telemetry",{}).get("requested_interval_ms")!=20:raise ValueError("clock policy")
    with (cap/"frame_timing.csv").open() as f:rows=list(csv.DictReader(f))
    start=np.array([int(r["submit_epoch_ns"]) for r in rows],dtype="i8");end=np.array([int(r["complete_epoch_ns"]) for r in rows],dtype="i8")
    gpu=np.array([int(r["gpu_ns"]) for r in rows],dtype="f8")/1e6
    wait=np.array([int(r["submit_wait_cpu_ns"]) for r in rows],dtype="f8")/1e6
    if np.any(end<=start) or np.any(start[1:]<end[:-1]) or np.max(np.abs((end-start)/1e6-wait))>5:raise ValueError("clock alignment")
    samples=[]
    clockfile=cap.parent/"gpu_clock.csv"
    raw=clockfile.read_bytes()
    with clockfile.open() as f:sample_rows=list(csv.reader(f))
    truncated_tail=bool(sample_rows and len(sample_rows[-1])!=9 and not raw.endswith(b"\n"))
    if truncated_tail:sample_rows.pop() # termination can interrupt the final line; coverage checked below
    for r in sample_rows:
            if len(r)!=9:raise ValueError("clock sample fields")
            r=[x.strip() for x in r];t=int(round(datetime.datetime.strptime(r[0],"%Y/%m/%d %H:%M:%S.%f").timestamp()*1e9))
            samples.append((t,r[1],int(r[2]),int(r[3]),int(r[4]),float(r[5]),float(r[6]),int(r[7]),r[8]))
    ts=np.array([s[0] for s in samples],dtype="i8")
    if len(ts)<10 or np.any(np.diff(ts)<=0) or ts[0]>start[8] or ts[-1]<end[63]:raise ValueError("clock coverage")
    mid=start+(end-start)//2
    i=np.searchsorted(ts,mid[8:64]);nearest=np.where(mid[8:64]-ts[i-1]<=ts[i]-mid[8:64],i-1,i)
    lag=np.abs(ts[nearest]-mid[8:64])/1e6
    if np.max(lag)>150:raise ValueError("sparse clock alignment")
    groups={}
    for k,mask in (("slow",gpu[8:64]>8.333333333),("within_budget",gpu[8:64]<=8.333333333)):
        si=np.unique(nearest[mask]);v=[samples[j] for j in si]
        groups[k]={"frame_count":int(mask.sum()),"unique_nearest_samples":len(v),"graphics_mhz_median":float(np.median([s[2] for s in v])) if v else None,"graphics_mhz_range":[min(s[2] for s in v),max(s[2] for s in v)] if v else None,"memory_mhz":sorted(set(s[4] for s in v)),"power_w_median":float(np.median([s[5] for s in v])) if v else None,"pstates":sorted(set(s[1] for s in v)),"clock_reasons":sorted(set(s[8] for s in v))}
    clocks=np.array([samples[j][2] for j in nearest],dtype="f8")
    correlation=float(np.corrcoef(clocks,gpu[8:64])[0,1]) if clocks.std()>0 else None
    return {"sample_count":len(samples),"truncated_terminal_sample":truncated_tail,"actual_interval_ms_median":float(np.median(np.diff(ts))/1e6),"nearest_lag_ms_max":float(lag.max()),"nearest_lag_ms_median":float(np.median(lag)),"unique_samples_in_window":int(np.unique(nearest).size),"groups":groups,"frame_nearest_clock_correlation":correlation,"frame_budget":a,"clock_sha256":digest(cap.parent/"gpu_clock.csv"),"limitations":["nvidia-smi sampled clock/power values are asynchronous and may be reused across frames; correlation is observational, not proof of cause.","Timestamp strings interpreted in the host local timezone; no power-policy changes, no dropped frames. Monitoring can perturb performance."]}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("capture");p.add_argument("output");a=p.parse_args();r=evaluate(a.capture)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    print({k:v for k,v in r.items() if k!="frame_budget"})
