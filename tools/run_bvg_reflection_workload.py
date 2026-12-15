"""V53 controlled same-build A/B captures of the actual planar reflection pass."""
import argparse,csv,json,subprocess,sys,time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
FLAGS="""--fallback-fine on --capture-only --temporal --motion --repair --fast-planar --compact-plane --raster-plane --far-plane --far-sun --receiver-repair --area-lights --warped-triangle --triangle-gi --oriented-grid-early --oriented-grid --expanded-oriented --oriented-charts --refined-charts --mesh-charts --filtered-probes --surface-gi --frustum --fused-mrt --lean-readback --stage-host --live-queue-vector --diagnostic-forward-final""".split()
SCHEDULE=(("main","a1"),("main","b1"),("main","a2"),("main","b2"),("side","a1"),("side","b1"),("close","a1"),("close","b1"))
def preflight():
    for attempt in range(12):
        raw=subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu,utilization.gpu","--format=csv,noheader,nounits"],text=True,timeout=5)
        rows=[[float(x.strip()) for x in r] for r in csv.reader(raw.splitlines())]
        if len(rows)!=1 or len(rows[0])!=2:raise ValueError("GPU selection")
        t,u=rows[0]
        if 0<=t<=65 and 0<=u<=25:return {"temperature_c":t,"utilization_pct":u,"idle_attempt":attempt}
        time.sleep(2)
    raise RuntimeError("idle/thermal preflight did not settle")
def main():
    p=argparse.ArgumentParser();p.add_argument("--root",type=Path,default=ROOT/"artifacts/visual_guardian");p.add_argument("--resume",action="store_true");a=p.parse_args()
    base=a.root.resolve();log=base/"v53_reflection_schedule.json"
    if a.resume:
        report=json.loads(log.read_text());done=report["runs"]
        if [(r["view"],r["mode"]) for r in done]!=list(SCHEDULE[:len(done)]) or any(r.get("exit_code")!=0 or not (base/r["output"]/"run.json").is_file() for r in done):raise ValueError("not a successful schedule prefix")
        report.setdefault("resume_notes",[]).append("explicit resume after bounded safe preflight; unchanged thresholds")
        remaining=SCHEDULE[len(done):]
    else:
        if log.exists():raise ValueError("schedule exists; use --resume")
        report={"policy":"same Release executable; paired baseline/telemetry, 2s natural idle; preflight <=65C and <=25% utilization; no power/clock changes","runs":[]}
        remaining=SCHEDULE
    def save():log.write_text(json.dumps(report,indent=2),encoding="utf-8")
    save()
    for view,mode in remaining:
        time.sleep(2);pre=preflight()
        name=f"v53_{view}_{mode}"
        out=base/name
        cmd=[sys.executable,str(ROOT/"tools/run_visual_guardian.py"),*FLAGS,"--view",view,"--resolution","1080p" if view=="main" else "720p","--output",str(out)]
        if mode.startswith("b"):cmd.append("--reflection-telemetry")
        entry={"view":view,"mode":mode,"preflight":pre,"output":name,"command":cmd}
        report["runs"].append(entry);save();print(view,mode,pre,flush=True)
        rc=subprocess.run(cmd,cwd=ROOT,timeout=210).returncode
        entry["exit_code"]=rc;save()
        if rc:return rc
    return 0
if __name__=="__main__":sys.exit(main())
