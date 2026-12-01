"""Moving-camera GI page demand vs full resident atlas, both native backends."""
from pathlib import Path
import os,sys,subprocess,re,json,time,math,csv,statistics
import numpy as np
from PIL import Image,ImageDraw
engine=Path(__file__).resolve().parents[1];root=engine/"artifacts/project-horizon"
bench=os.environ.get("BLACK_GI_CAMERA_BENCH")=="1"
p=Path(os.environ.get("BLACK_GI_CAMERA_OUTPUT",str(root/"cinematics/v99_gi_camera"))).resolve()
p.mkdir(parents=True,exist_ok=True)
n=240;w,h=1280,720
cam=p/"camera.txt";poses=[]
for i in range(n):
    pitch=0 if i<45 else min(60.,(i-45)*2) if i<105 else max(0.,60-(i-105)*.6)
    a=math.radians(pitch)
    poses.append(f"2.2 35.2 -0.2 {2.2+5*math.cos(a):.8f} {35.2+5*math.sin(a):.8f} -0.2\n")
cam.write_text(f"HORIZON_CAMERA_V1 {n}\n"+"".join(poses))
def temp():return float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip())
def stats(xs):
    a=sorted(xs);return dict(n=len(a),median=statistics.median(a),p95=a[int(.95*(len(a)-1))],max=max(a),above8333=sum(x>8.33333333 for x in a))
for api in sys.argv[1:] or ["vulkan"]:
    metrics=p/f"{api}_metrics.json";assert not metrics.exists()
    result={}
    for mode in ("d","c"):
        t=temp()
        for _ in range(12):
            if t<72:break
            time.sleep(3);t=temp()
        assert t<78;print(api,mode,"preflight",t,flush=True)
        env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
        env.update(BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",BLACK_HORIZON_MANIFEST_GI_ROOM=mode)
        if bench:env["BLACK_HORIZON_MANIFEST_BENCH"]="1"
        stem=p/f"{api}_{mode}";out=stem.with_suffix(".csv" if bench else ".rgba")
        assert not out.exists() and not stem.with_suffix(".log").exists()
        proc=subprocess.run([str(engine/"build/Release/project_horizon_manifest_capture.exe"),str(root),str(root/"scenes/v57_packed_normal/scene.txt"),str(out),api,"prepared","720p","physicalfast","wide4x",str(cam)],env=env,cwd=engine,capture_output=True,text=True,timeout=360)
        log=proc.stdout+proc.stderr;stem.with_suffix(".log").write_text(log)
        if proc.returncode:print(log[-3000:],flush=True);raise RuntimeError(proc.returncode)
        epochs=[int(e) for i,e,r in re.findall(r"GI_PAGE_FRAME (\d+) epoch=(\d+) reused=(\d+)",log)]
        residents=[int(r) for i,r,c,v,b in re.findall(r"GI_ATLAS_FRAME (\d+) resident=(\d+) completed=(\d+) revision=(\d+) building=(\d+)",log)]
        assert len(epochs)==len(residents)==n
        r=dict(epochs=epochs[-1],resident_min=min(residents),resident_max=max(residents))
        if mode=="c":
            demand=[(int(i),int(a),int(b),int(c),int(d)) for i,a,b,c,d in re.findall(r"GI_CAMERA_DEMAND (\d+) required=(\d+) prefetch=(\d+) target=(\d+) covered=(\d+)",log)]
            assert len(demand)==n
            r["coverage_misses"]=sum(not x[4] for x in demand)
            r["switch_frames"]=[i for i in range(1,n) if epochs[i]!=epochs[i-1]]
            r["stage_ms"]=[float(t) for i,t in re.findall(r"GI_PAGE_STAGE (\d+) ms=([\d.eE+-]+)",log)]
            r["io"]=[dict(frame=int(i),bytes=int(b),ms=float(t)) for i,b,t in re.findall(r"GI_PAGE_IO (\d+) bytes=(\d+) ms=([\d.eE+-]+)",log)]
            print(api,"demand",r,flush=True)
            assert epochs[-1]==2 and min(residents)==1 and residents[-1]==2 and r["coverage_misses"]==0
        else:assert epochs[-1]==0 and min(residents)==2
        if bench:
            rows=list(csv.DictReader(out.open()));assert len(rows)==n-16
            r["gpu_ms"]=stats([int(x["gpu_frame_ns"])/1e6 for x in rows]);r["cpu_ms"]=stats([float(x["cpu_ms"]) for x in rows])
            r["gi_ms"]=stats([int(x["gpu_gi_ns"])/1e6 for x in rows])
        else:assert out.stat().st_size==n*w*h*4
        result[mode]=r;print(api,mode,r,flush=True)
    if not bench:
        control=np.memmap(p/f"{api}_d.rgba",dtype=np.uint8,mode="r",shape=(n,h,w,4))
        actual=np.memmap(p/f"{api}_c.rgba",dtype=np.uint8,mode="r",shape=(n,h,w,4))
        diffs=[int(np.count_nonzero(np.any(control[i]!=actual[i],axis=2))) for i in range(n)]
        result["c"]["different_frames"]=sum(bool(d) for d in diffs);result["c"]["max_different_pixels"]=max(diffs)
        assert not any(diffs),[(i,d) for i,d in enumerate(diffs) if d][:15]
        sheet=Image.new("RGB",(960,580),(24,29,36));draw=ImageDraw.Draw(sheet)
        for j,i in enumerate([44,result["c"]["switch_frames"][0],120,result["c"]["switch_frames"][1]]):
            im=Image.fromarray(actual[i,:,:,:3]);x=j%2*480;y=j//2*290
            sheet.paste(im.resize((480,270)),(x,y));draw.text((x+4,y+273),f"{api} camera frame {i}",fill="white")
        sheet.save(p/f"{api}_compare.png");del control,actual
        for mode in ("c","d"):(p/f"{api}_{mode}.rgba").unlink()
    metrics.write_text(json.dumps(result,indent=2));print(api,"verified",result,flush=True)
