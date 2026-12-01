"""Paired exact-world GI benchmark: alternate saved reference and candidate binaries."""
import argparse, csv, hashlib, json, os, statistics, subprocess, time
from pathlib import Path

engine=Path(__file__).resolve().parents[1]
root=engine/"artifacts/project-horizon"
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("reference",type=Path)
parser.add_argument("candidate",type=Path)
parser.add_argument("output",type=Path)
parser.add_argument("--api",choices=("vulkan","d3d12"),action="append")
parser.add_argument("--resolution",choices=("720p","1080p"),default="720p")
parser.add_argument("--pairs",type=int,default=2)
args=parser.parse_args()
if args.pairs<1 or args.pairs>10:parser.error("pairs must be between 1 and 10")
executables={"reference":args.reference.resolve(strict=True),"candidate":args.candidate.resolve(strict=True)}
output=args.output.resolve();output.mkdir(parents=True,exist_ok=False)
manifest={"binary_sha256":{k:hashlib.sha256(v.read_bytes()).hexdigest() for k,v in executables.items()},"resolution":args.resolution,"runs":[]}

def temperature():
    return float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip())

def stats(xs):
    a=sorted(xs);return {"n":len(a),"median":statistics.median(a),"p95":a[int(.95*(len(a)-1))],"max":max(a),"over_8_333ms":sum(x>8.333333 for x in a)}

camera=output/"camera.txt"
camera.write_text("HORIZON_CAMERA_V1 64\n"+"2.2 34.31 -0.2 7.5 33.8 1\n"*64)
env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
env["PATH"]=str(engine/"build/Release")+os.pathsep+env.get("PATH","")
env.update(BLACK_HORIZON_MANIFEST_BENCH="1",BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",BLACK_HORIZON_MANIFEST_GI_WORLD="2")
for api in args.api or ("vulkan","d3d12"):
    for pair in range(args.pairs):
        order=("reference","candidate") if pair%2==0 else ("candidate","reference")
        for variant in order:
            t=temperature()
            for _ in range(20):
                if t<68:break
                time.sleep(3);t=temperature()
            if t>=68:raise RuntimeError(f"GPU too warm for comparison: {t}")
            stem=output/f"{api}_{pair}_{variant}"
            cmd=[str(executables[variant]),str(root),str(root/"scenes/v57_packed_normal/scene.txt"),str(stem.with_suffix(".csv")),api,"prepared",args.resolution,"physicalfast","wide4x",str(camera)]
            run=subprocess.run(cmd,env=env,cwd=engine,capture_output=True,text=True,timeout=360)
            stem.with_suffix(".log").write_text(run.stdout+run.stderr)
            run.check_returncode()
            with stem.with_suffix(".csv").open() as f:rows=list(csv.DictReader(f))
            assert len(rows)==48,(stem,len(rows))
            row={"api":api,"pair":pair,"variant":variant,"preflight_c":t,"postflight_c":temperature(),"gpu_ms":stats([int(x["gpu_frame_ns"])/1e6 for x in rows]),"cpu_ms":stats([float(x["cpu_ms"]) for x in rows])}
            manifest["runs"].append(row)
            (output/"metrics.json").write_text(json.dumps(manifest,indent=2))
            print(json.dumps(row),flush=True)
