"""V54 chart-50 A/B and matched GI-zero capture sequence."""
import argparse,csv,json,subprocess,sys,time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
COMMON="""--capture-only --temporal --motion --compact-plane --raster-plane --far-plane --far-sun --receiver-repair --area-lights --frustum --fused-mrt --lean-readback --stage-host""".split()
CHART="""--warped-triangle --triangle-gi --oriented-grid-early --oriented-grid --expanded-oriented --oriented-charts --refined-charts --mesh-charts --filtered-probes --surface-gi""".split()
SCHEDULE=(("base",()),("candidate",("--chart50-refined",)),("gi_zero",("--control","gi-zero")))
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
    p=argparse.ArgumentParser();p.add_argument("--root",type=Path,default=ROOT/"artifacts/visual_guardian");a=p.parse_args()
    base=a.root.resolve();log=base/"v54_chart50_schedule.json"
    if log.exists() or any((base/f"v54_chart50_{n}").exists() for n,_ in SCHEDULE):raise ValueError("V54 chart-50 outputs exist")
    report={"policy":"same Release executable, scene, camera and direct-light settings; original chart vs opt-in 2x chart 50 vs matched GI-zero control; safe <=65C/25% idle preflight; no power/clock changes","runs":[]}
    def save():log.write_text(json.dumps(report,indent=2),encoding="utf-8")
    save()
    for name,extra in SCHEDULE:
        time.sleep(2);pre=preflight();out=base/f"v54_chart50_{name}"
        cmd=[sys.executable,str(ROOT/"tools/run_visual_guardian.py"),*COMMON,*CHART,"--resolution","1080p","--output",str(out),*extra]
        entry={"mode":name,"preflight":pre,"output":out.name,"command":cmd};report["runs"].append(entry);save()
        print(name,pre,flush=True)
        rc=subprocess.run(cmd,cwd=ROOT,timeout=210).returncode
        entry["exit_code"]=rc;save()
        if rc:return rc
    return 0
if __name__=="__main__":sys.exit(main())
