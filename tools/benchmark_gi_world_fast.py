"""Benchmark chart-free world GI against no-GI and exact-visibility references."""
from pathlib import Path
import os,subprocess,re,json,sys,time,statistics,csv
engine=Path(__file__).resolve().parents[1]
root=engine/"artifacts/project-horizon"
outdir=root/"analysis/v99_gi_world_perf_fast_flagged"
outdir.mkdir(parents=True,exist_ok=True)
apis=sys.argv[1:] or ["vulkan","d3d12"]
resolutions=["720p","1080p"]
def stats(values):
    a=sorted(values)
    return {"n":len(a),"median":statistics.median(a),"p95":a[int(.95*(len(a)-1))],"max":max(a),"over_8_333ms":sum(x>8.333333 for x in a)}
def temp():
    return float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip())
result={}
for api in apis:
  for resolution in resolutions:
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    n=64
    camera=outdir/f"{api}_{resolution}_camera.txt"
    camera.write_text(f"HORIZON_CAMERA_V1 {n}\n"+"2.2 34.31 -0.2 7.5 33.8 1\n"*n)
    modes=("0","1","2") if resolution=="720p" else ("0","2")
    for mode in modes:
      key=f"{api}_{resolution}_{mode}"
      out=outdir/f"{key}.csv";logpath=outdir/f"{key}.log"
      assert not out.exists() and not logpath.exists(),key
      t=temp()
      while t>=72:
        time.sleep(3);t=temp()
      env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
      env.update(
        BLACK_HORIZON_MANIFEST_BENCH="1",
        BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",
        BLACK_HORIZON_MANIFEST_BAKED_AO="1",
        BLACK_HORIZON_MANIFEST_THIN_GLASS="1",
        BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",
        BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",
        BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",
        BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",
        BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",
        BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",
        BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",
        BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",
        BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",
      )
      if mode!="0":env["BLACK_HORIZON_MANIFEST_GI_WORLD"]=mode
      if mode=="2":env["BLACK_HORIZON_MANIFEST_GI_WORLD_FAST_UNKNOWN"]="1"
      cmd=[
        str(engine/"build/Release/project_horizon_manifest_capture.exe"),
        str(root),str(root/"scenes/v57_packed_normal/scene.txt"),
        str(out),api,"prepared",resolution,"physicalfast","wide4x",str(camera)
      ]
      proc=subprocess.run(cmd,env=env,cwd=engine,capture_output=True,text=True,timeout=600)
      log=proc.stdout+proc.stderr;logpath.write_text(log)
      if proc.returncode:
        print(log[-5000:]);raise SystemExit(proc.returncode)
      rows=list(csv.DictReader(out.open()))
      assert len(rows)==n-16,(key,len(rows),log[-2000:])
      gpu=stats([int(x["gpu_frame_ns"])/1e6 for x in rows])
      cpu=stats([float(x["cpu_ms"]) for x in rows])
      result[key]={"gpu_ms":gpu,"cpu_ms":cpu}
      print(key,json.dumps(result[key]),flush=True)
(outdir/"metrics.json").write_text(json.dumps(result,indent=2))
for api in apis:
  for resolution in resolutions:
    base=result.get(f"{api}_{resolution}_0")
    gi=result.get(f"{api}_{resolution}_2")
    exact=result.get(f"{api}_{resolution}_1")
    if base and gi:
      gi["incremental_median_ms"]=gi["gpu_ms"]["median"]-base["gpu_ms"]["median"]
      if exact:gi["exact_to_certified_median_ratio"]=exact["gpu_ms"]["median"]/max(gi["gpu_ms"]["median"],1e-6)
(outdir/"metrics.json").write_text(json.dumps(result,indent=2))
print(json.dumps(result,indent=2))
