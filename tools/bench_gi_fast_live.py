"""No-readback paired legacy, optimized and rapid-edit native frame benchmarks."""
from pathlib import Path
import os,sys,subprocess,re,json,csv,statistics
engine=Path(__file__).resolve().parents[1];root=engine/"artifacts/project-horizon"
p=Path(os.environ.get("BLACK_GI_BENCH_OUTPUT",str(root/"analysis/v92_gi_fast_bench"))).resolve();p.mkdir(parents=True,exist_ok=True)
modes=tuple(os.environ.get("BLACK_GI_BENCH_MODES","4,6,7").split(","))
if not modes or len(set(modes))!=len(modes) or any(m not in ("4","6","7","8","9","A","B","C","D") for m in modes):
    raise ValueError("BLACK_GI_BENCH_MODES must be a unique comma-separated subset of 4,6,7,8,9,A,B,C,D")
pose="2.2 34.31 -0.2 7.5 33.8 1\n";n=144
cam=p/"camera.txt";cam.write_text(f"HORIZON_CAMERA_V1 {n}\n"+pose*n)
def stats(a):
    a=sorted(a)
    return dict(n=len(a),median=statistics.median(a),p95=a[int(.95*(len(a)-1))],max=max(a),above8333=sum(x>8.333333333 for x in a))
for api in sys.argv[1:] or ["vulkan"]:
    result={}
    if (p/f"{api}_metrics.json").exists():
        raise FileExistsError(f"Existing metrics: {p}/{api}_metrics.json; use a fresh output directory")
    for mode in modes:
        t=float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip())
        print(api,mode,"preflight",t,flush=True);assert t<78
        env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
        env.update(BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",BLACK_HORIZON_MANIFEST_GI_ROOM=mode,BLACK_HORIZON_MANIFEST_BENCH="1")
        out=p/f"{api}_{mode}.csv";assert not out.exists()
        proc=subprocess.run([str(engine/"build/Release/project_horizon_manifest_capture.exe"),str(root),str(root/"scenes/v57_packed_normal/scene.txt"),str(out),api,"prepared","720p","physicalfast","wide4x",str(cam)],env=env,cwd=engine,capture_output=True,text=True,timeout=360)
        log=proc.stdout+proc.stderr;(p/f"{api}_{mode}.log").write_text(log);print(log[-1000:],flush=True);assert proc.returncode==0
        rows=list(csv.DictReader(out.open()));assert len(rows)==n-16
        states={int(s):(int(i),int(r),int(b)) for i,s,r,b in re.findall(r"GI_BENCH (\d+) serial=(\d+) revision=(\d+) building=(\d+)",log)}
        assert len(states)==n
        final=3 if mode in ("7","9","B","D") else 1
        published=[i for i,r,b in states.values() if r==final];assert published
        first=min(published);last_edit=24 if mode in ("7","9","B","D") else 8
        by_frame={i:r for i,r,b in states.values()}
        assert first>last_edit and all(r==final for i,r,b in states.values() if i>=first)
        assert all(r==by_frame[last_edit] for i,r,b in states.values() if last_edit<=i<first)
        if mode not in ("8","9","A","B"):assert all(r==0 for i,r,b in states.values() if i<first)
        work={int(s):(int(stage),int(count),int(special),int(matched),int(base)) for s,stage,count,special,matched,base in re.findall(r"GI_WORK (\d+) stage=(\d+) count=(\d+) special=(\d+) matched=(\d+) base=(\d+)",log)}
        assert len(work)==n
        assert all(0<=int(r["gpu_gi_ns"])<=int(r["gpu_frame_ns"]) for r in rows)
        matched=max(w[3] for w in work.values())
        if mode in ("A","B"):assert matched>=n-8
        batches=[r for r in rows if work[int(r["serial"])][1] and not work[int(r["serial"])][2]]
        counts={}
        for r in batches:
            stage,count,*_=work[int(r["serial"])]
            key=f"{stage}:{count}";counts[key]=counts.get(key,0)+1
        result[mode]={"publish_frame":first,"latency_frames":first-last_edit,"matched":matched,"batches":counts,"gi_batch_ms":stats([int(r["gpu_gi_ns"])/1e6 for r in batches])}
        if mode in ("C","D"):
            steps={int(s):(int(i),int(t)) for s,i,t in re.findall(r"GI_BLEND_BENCH (\d+) step=(\d+) total=(\d+)",log)}
            assert len(steps)==n and all(t==16 for _,t in steps.values())
            blend=[r for r in rows if states[int(r["serial"])][1]==final and first<=states[int(r["serial"])][0]<first+16]
            assert len(blend)==16 and [steps[int(r["serial"])][0] for r in blend]==list(range(1,17))
            result[mode]["blend"]={"gpu_ms":stats([int(r["gpu_frame_ns"])/1e6 for r in blend]),"gi_ms":stats([int(r["gpu_gi_ns"])/1e6 for r in blend])}
        for tag,group in [("building",[r for r in rows if states[int(r["serial"])][2]]),("published",[r for r in rows if states[int(r["serial"])][1]==final])]:
            result[mode][tag]={"gpu_ms":stats([int(r["gpu_frame_ns"])/1e6 for r in group]),"cpu_ms":stats([float(r["cpu_ms"]) for r in group])}
        print(api,mode,result[mode],flush=True);(p/f"{api}_metrics.json").write_text(json.dumps(result,indent=2))
