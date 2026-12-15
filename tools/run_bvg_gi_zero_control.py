"""V54 matched GI-zero control for physical lighting attribution; no quality tuning."""
import argparse,csv,subprocess,sys,time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
FLAGS="""--capture-only --temporal --motion --compact-plane --raster-plane --far-plane --far-sun --receiver-repair --area-lights --warped-triangle --triangle-gi --oriented-grid-early --oriented-grid --expanded-oriented --oriented-charts --refined-charts --mesh-charts --filtered-probes --surface-gi --frustum --fused-mrt --lean-readback --stage-host""".split()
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
    p=argparse.ArgumentParser();p.add_argument("--output",type=Path,default=ROOT/"artifacts/visual_guardian/v54_gi_zero_control");a=p.parse_args()
    time.sleep(2);pre=preflight();out=a.output.resolve()
    cmd=[sys.executable,str(ROOT/"tools/run_visual_guardian.py"),*FLAGS,"--resolution","1080p","--output",str(out),"--control","gi-zero"]
    print("GI-zero matched-control preflight",pre,flush=True)
    return subprocess.run(cmd,cwd=ROOT,timeout=210).returncode
if __name__=="__main__":sys.exit(main())
