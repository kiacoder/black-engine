"""V51/V52: bounded sequential A/B/A benchmarks, no clock/power policy changes."""
import argparse,csv,json,subprocess,sys,time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
FLAGS="--fallback-fine on --capture-only --temporal --motion --compact-plane --raster-plane --far-plane --far-sun --receiver-repair --area-lights --warped-triangle --triangle-gi --oriented-grid-early --oriented-grid --expanded-oriented --oriented-charts --refined-charts --mesh-charts --filtered-probes --surface-gi --frustum --fused-mrt --lean-readback --stage-host --live-queue-vector --diagnostic-forward-final".split()
def preflight():
    # Allow bounded natural idle settling. Never change GPU policy.
    for attempt in range(12):
        raw=subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu,utilization.gpu","--format=csv,noheader,nounits"],text=True,timeout=5)
        rows=[[float(x.strip()) for x in r] for r in csv.reader(raw.splitlines())]
        if len(rows)!=1 or len(rows[0])!=2:raise ValueError("GPU selection")
        t,u=rows[0]
        if 0<=t<=65 and 0<=u<=25:return {"temperature_c":t,"utilization_pct":u,"idle_attempt":attempt}
        time.sleep(2)
    raise RuntimeError("idle/thermal preflight did not settle")
def main():
    p=argparse.ArgumentParser();p.add_argument("root",type=Path);p.add_argument("--resume",action="store_true");a=p.parse_args()
    base=a.root.resolve();log=base/"v51_v52_schedule.json"
    modes={"main":("a1","b1","a2","b2","a3","a4"),"side":("a1","b1","a2"),"close":("a1","b1","a2")}
    schedule=[(v,m) for v,ms in modes.items() for m in ms]
    report={"policy":"same-build sequential runs; no clock changes; fixed 2s natural idle before each preflight; all nonreadback frames 8..63", "runs":[]}
    if a.resume:
        report=json.loads(log.read_text());done=report["runs"]
        if [(r["view"],r["mode"]) for r in done]!=schedule[:len(done)] or any(r.get("exit_code")!=0 or not (base/r["output"]/"run.json").is_file() for r in done):raise ValueError("not a successful prefix")
        report.setdefault("resume_notes",[]).append("explicit restart after bounded idle/thermal preflight stopped the original schedule; unchanged thresholds")
        schedule=schedule[len(done):]
    elif log.exists():raise ValueError("schedule exists")
    if any((base/f"v52_{v}_{m}").exists() for v,m in schedule):raise ValueError("output exists")
    def save():log.write_text(json.dumps(report,indent=2),encoding="utf-8")
    save()
    for v,m in schedule:
        time.sleep(2)
        pre=preflight();out=base/f"v52_{v}_{m}"
        cmd=[sys.executable,str(ROOT/"tools/run_visual_guardian.py"),*FLAGS,"--view",v,"--resolution","1080p" if v=="main" else "720p","--output",str(out)]
        if m.startswith("b"):cmd+=["--planar-empty"]
        entry={"view":v,"mode":m,"preflight":pre,"output":out.name};report["runs"].append(entry);save()
        print(v,m,pre,flush=True)
        rc=subprocess.run(cmd,cwd=ROOT,timeout=210).returncode
        entry["exit_code"]=rc;save()
        if rc:return rc
    return 0
if __name__=="__main__":sys.exit(main())
