"""Paired conservative GI candidate benchmarks using one binary and identical scene settings."""
import argparse,csv,json,os,statistics,subprocess,time
from pathlib import Path
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("output",type=Path)
parser.add_argument("--resolution",choices=("720p","1080p"),default="720p")
parser.add_argument("--pairs",type=int,default=2)
parser.add_argument("--scene",default="v59_cable_quality",choices=("v59_cable_quality","v60_reflection_lab"))
parser.add_argument("--exe",type=Path)
parser.add_argument("--reflections",action="store_true")
args=parser.parse_args()
assert 1<=args.pairs<=5
engine=Path(__file__).resolve().parents[1];root=engine/"artifacts/project-horizon"
exe=(args.exe or engine/"build/Release/project_horizon_manifest_capture.exe").resolve(strict=True)
out=args.output.resolve();out.mkdir(parents=True,exist_ok=False)
cam=out/"camera.txt";cam.write_text("HORIZON_CAMERA_V1 64\n"+"2.2 34.31 -0.2 7.5 33.8 1\n"*64)
env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
env["PATH"]=str(engine/"build/Release")+os.pathsep+env.get("PATH","")
env.update(BLACK_HORIZON_MANIFEST_BENCH="1",BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",BLACK_HORIZON_MANIFEST_GI_WORLD="2",BLACK_HORIZON_MANIFEST_SPATIAL_AA="1",BLACK_ENGINE_HDR_EXPOSURE="1")
if args.reflections:env["BLACK_HORIZON_MANIFEST_LOCAL_REFLECTION"]="1"
def temp():return float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip())
def stats(values):
    a=sorted(values)
    return dict(n=len(a),median=statistics.median(a),p95=a[int(.95*(len(a)-1))],max=max(a))
runs=[]
for pair in range(args.pairs):
    for mode in (("off","on") if pair%2==0 else ("on","off")):
        for _ in range(20):
            t=temp()
            if t<68:break
            time.sleep(3)
        else:raise RuntimeError("GPU temperature too high")
        env["BLACK_HORIZON_MANIFEST_GI_CANDIDATES"]="4" if mode=="on" else "3"
        stem=out/f"{pair}_{mode}"
        run=subprocess.run([str(exe),str(root),str(root/"scenes"/args.scene/"scene.txt"),str(stem.with_suffix(".csv")),"vulkan","prepared",args.resolution,"physicalfast","wide4x",str(cam)],env=env,cwd=engine,capture_output=True,text=True,timeout=240)
        stem.with_suffix(".log").write_text(run.stdout+run.stderr)
        run.check_returncode()
        assert ("GI_WORLD_CERTIFIED_CANDIDATE_FIELD" in run.stdout)==(mode=="on")
        with stem.with_suffix(".csv").open() as f:rows=list(csv.DictReader(f))
        assert len(rows)==48
        row=dict(pair=pair,mode=mode,resolution=args.resolution,scene=args.scene,temp_before=t,temp_after=temp(),gpu_ms=stats([int(x["gpu_frame_ns"])/1e6 for x in rows]),cpu_ms=stats([float(x["cpu_ms"]) for x in rows]))
        runs.append(row);(out/"metrics.json").write_text(json.dumps(runs,indent=2));print(json.dumps(row),flush=True)
