"""Verify matched full/lean diagnostic captures, not a frame-rate benchmark."""
import argparse,csv,hashlib,json
from pathlib import Path
import numpy as np

def compare(full,lean):
    full,lean=Path(full),Path(lean)
    def digest(p):
        with p.open("rb") as f:return hashlib.file_digest(f,"sha256").hexdigest()
    files=lambda p:{f.relative_to(p).as_posix() for f in p.rglob("*.raw")}
    a,b=files(full),files(lean)
    changed=sorted(f for f in a&b if digest(full/f)!=digest(lean/f))
    def telemetry(root):
        with (root/"readback.csv").open(newline="") as f:rows=list(csv.DictReader(f))
        if [int(r["frame"]) for r in rows]!=list(range(80)):raise ValueError("invalid frame IDs")
        for r in rows:
            for k in ("copy_bytes","gpu_ns","submit_wait_cpu_ns"):r[k]=int(r[k])
            if r["mode"] not in ("none","motion","temporal","full") or min(r["copy_bytes"],r["gpu_ns"])<0 or r["submit_wait_cpu_ns"]<=0 or (r["mode"]=="none")!=(r["copy_bytes"]==0) or (r["copy_bytes"]==0)!=(r["gpu_ns"]==0):raise ValueError("invalid transfer record")
        return rows
    x,y=telemetry(full),telemetry(lean)
    if any(r["mode"]!="full" for r in x[64:]) or any(r["mode"]!="motion" for r in y[64:72]) or any(r["mode"]!="temporal" for r in y[72:79]) or y[79]["mode"]!="full":raise ValueError("unexpected capture policy")
    if any(r["mode"]!="none" for r in x[:64]+y[:64]):raise ValueError("unexpected early transfer")
    if x[-1]["copy_bytes"]!=y[-1]["copy_bytes"]:raise ValueError("final transfer volume differs")
    def stats(r):
        return {"copy_bytes":sum(v["copy_bytes"] for v in r),"measured_copy_bytes":sum(v["copy_bytes"] for v in r[24:72]),"motion_copy_median_ms":float(np.median([v["gpu_ns"] for v in r[64:72]])/1e6),"fixed_pose_copy_median_ms":float(np.median([v["gpu_ns"] for v in r[72:79]])/1e6),"motion_submit_wait_median_ms":float(np.median([v["submit_wait_cpu_ns"] for v in r[64:72]])/1e6)}
    fs,ls=stats(x),stats(y)
    return {"scope":"same executable and capture options except readback policy; timings single-run observations, not end-to-end frame rate","raw_files_compared":len(a&b),"missing_in_lean":sorted(a-b),"extra_in_lean":sorted(b-a),"changed":changed,"full":fs,"lean":ls,"copy_reduction_fraction":1-ls["copy_bytes"]/fs["copy_bytes"],"passed":bool(a==b and not changed and ls["copy_bytes"]<fs["copy_bytes"])}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("full",type=Path);p.add_argument("lean",type=Path);p.add_argument("--output",type=Path,required=True);a=p.parse_args()
    r=compare(a.full,a.lean);a.output.write_text(json.dumps(r,indent=2));print(json.dumps(r,indent=2));raise SystemExit(0 if r["passed"] else 1)
