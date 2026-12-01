"""Native GPU full-frame timestamps with verification readback disabled."""
from pathlib import Path
import os,sys,subprocess,re,json,csv,statistics
engine=Path(__file__).resolve().parents[1];root=engine/"artifacts/project-horizon"
p=root/"analysis/v91_gi_live_bench";p.mkdir(exist_ok=True)
pose="2.2 34.31 -0.2 7.5 33.8 1\n";n=144
cam=p/"camera.txt";cam.write_text(f"HORIZON_CAMERA_V1 {n}\n"+pose*n)
def stats(a):
    a=sorted(a)
    return dict(n=len(a),median=statistics.median(a),p95=a[int(.95*(len(a)-1))],max=max(a))
for api in sys.argv[1:] or ["vulkan"]:
    result={}
    for mode in ("4","5"):
        t=float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip())
        print(api,mode,"preflight",t,flush=True);assert t<78
        env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
        env.update(BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",BLACK_HORIZON_MANIFEST_GI_ROOM=mode,BLACK_HORIZON_MANIFEST_BENCH="1")
        out=p/f"{api}_{mode}.csv";assert not out.exists()
        proc=subprocess.run([str(engine/"build/Release/project_horizon_manifest_capture.exe"),str(root),str(root/"scenes/v57_packed_normal/scene.txt"),str(out),api,"prepared","720p","physicalfast","wide4x",str(cam)],env=env,cwd=engine,capture_output=True,text=True,timeout=360)
        log=proc.stdout+proc.stderr;(p/f"{api}_{mode}.log").write_text(log);print(log[-2000:],flush=True);assert proc.returncode==0
        rows=list(csv.DictReader(out.open()));assert len(rows)==n-16
        if mode=="4":
            states={int(s):(int(i),int(r),int(b)) for i,s,r,b in re.findall(r"GI_BENCH (\d+) serial=(\d+) revision=(\d+) building=(\d+)",log)}
            assert len(states)==n
            published=[i for i,r,b in states.values() if r==1];assert published
            result["publish_frame"]=min(published)
            for tag,group in [("building",[r for r in rows if states[int(r["serial"])][2]]),("published",[r for r in rows if states[int(r["serial"])][1]==1])]:
                result[tag]={"gpu_ms":stats([int(r["gpu_frame_ns"])/1e6 for r in group]),"cpu_ms":stats([float(r["cpu_ms"]) for r in group])}
        else:result["static"]={"gpu_ms":stats([int(r["gpu_frame_ns"])/1e6 for r in rows]),"cpu_ms":stats([float(r["cpu_ms"]) for r in rows])}
    (p/f"{api}_metrics.json").write_text(json.dumps(result,indent=2));print(api,result,flush=True)
