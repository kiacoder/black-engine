"""Verify bounded resident regional GI atlas against monolithic two-bounce render."""
from pathlib import Path
import os,sys,subprocess,re,json,csv,statistics,time
import numpy as np
from PIL import Image,ImageDraw
engine=Path(__file__).resolve().parents[1];root=engine/"artifacts/project-horizon"
bench=os.environ.get("BLACK_GI_ATLAS_BENCH")=="1"
p=Path(os.environ.get("BLACK_GI_ATLAS_OUTPUT",str(root/"cinematics/v99_gi_atlas"))).resolve()
p.mkdir(parents=True,exist_ok=True)
modes=os.environ.get("BLACK_GI_ATLAS_MODES","Y,Z").split(",")
assert modes and len(set(modes))==len(modes) and all(m in ("Y","Z") for m in modes)
n=320 if bench else 240;w,h=1280,720
cam=p/("bench_camera.txt" if bench else "capture_camera.txt")
cam.write_text(f"HORIZON_CAMERA_V1 {n}\n"+"2.2 34.31 -0.2 7.5 33.8 1\n"*n)
def stats(a):
    a=sorted(a);return dict(n=len(a),median=statistics.median(a),p95=a[int(.95*(len(a)-1))],max=max(a),above8333=sum(x>8.333333333 for x in a))
def temp():
    return float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip())
for api in sys.argv[1:] or ["vulkan"]:
    metrics=p/f"{api}_{'bench' if bench else 'capture'}_metrics.json"
    assert not metrics.exists()
    result={}
    for mode in modes:
        t=temp()
        for _ in range(12):
            if t<72:break
            time.sleep(3);t=temp()
        print(api,mode,"preflight",t,flush=True);assert t<78
        env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
        env.update(BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",BLACK_HORIZON_MANIFEST_GI_ROOM=mode)
        if bench:env["BLACK_HORIZON_MANIFEST_BENCH"]="1"
        stem=p/f"{api}_{mode}_{'bench' if bench else 'capture'}";out=stem.with_suffix(".csv" if bench else ".rgba")
        assert not out.exists() and not stem.with_suffix(".log").exists()
        proc=subprocess.run([str(engine/"build/Release/project_horizon_manifest_capture.exe"),str(root),str(root/"scenes/v57_packed_normal/scene.txt"),str(out),api,"prepared","720p","physicalfast","wide4x",str(cam)],env=env,cwd=engine,capture_output=True,text=True,timeout=360)
        log=proc.stdout+proc.stderr;stem.with_suffix(".log").write_text(log)
        if proc.returncode:print(log[-3000:],flush=True);raise RuntimeError(proc.returncode)
        framespec={int(i):(int(r),int(c),int(v),int(b)) for i,r,c,v,b in re.findall(r"GI_ATLAS_FRAME (\d+) resident=(\d+) completed=(\d+) revision=(\d+) building=(\d+)",log)}
        assert len(framespec)==n and all(r==2 and 0<=c<=2 for r,c,v,b in framespec.values())
        revisions=[v for r,c,v,b in framespec.values()]
        assert revisions[0]==0 and all(0<=b-a<=1 for a,b in zip(revisions,revisions[1:]))
        for i in range(1,n):
            if revisions[i]!=revisions[i-1]:assert framespec[i][1]==2 and framespec[i][3]==0
        start=80;last=start+(23 if mode=="Z" else 0)
        warm=revisions.index(1);final=revisions.index(revisions[-1])
        assert 0<warm<start and revisions[start-1]==1 and final>last and final<n-1
        assert revisions[-1]>=2 and framespec[n-1][3]==0
        r=dict(warmup=warm,settled=final,latency_after_last_edit=final-last,publications=revisions[-1])
        if bench:
            rows=list(csv.DictReader(out.open()));assert len(rows)==n-16
            states={int(s):int(i) for i,s in re.findall(r"GI_BENCH (\d+) serial=(\d+)",log)}
            assert all(0<=int(x["gpu_gi_ns"])<=int(x["gpu_frame_ns"]) for x in rows)
            for tag,group in [("building",[x for x in rows if framespec[states[int(x["serial"])]][3]]),("edit_to_settle",[x for x in rows if start<=states[int(x["serial"])]<=final]),("settled",[x for x in rows if states[int(x["serial"])]>final])]:
                r[tag]={k:stats([float(x[col])/scale for x in group]) for k,col,scale in [("gpu_ms","gpu_frame_ns",1e6),("cpu_ms","cpu_ms",1),("gi_ms","gpu_gi_ns",1e6)]}
        else:
            assert out.stat().st_size==n*w*h*4
            frames=np.memmap(out,dtype=np.uint8,mode="r",shape=(n,h,w,4))
            assert all(np.array_equal(frames[i],frames[0]) for i in range(warm))
            assert all(np.array_equal(frames[i],frames[warm]) for i in range(warm,start))
            assert all(np.array_equal(frames[i],frames[final]) for i in range(final,n))
            if mode=="Y":
                assert all(np.array_equal(frames[i],frames[start]) for i in range(start,final))
            for name,i in [("seed",0),("initial",warm),("direct",last),("final",final)]:
                Image.fromarray(frames[i,:,:,:3]).save(p/f"{api}_{mode}_{name}.png")
            ref=np.asarray(Image.open(root/"cinematics/v98_gi_two_bounce"/f"{api}_U_final.png"))
            delta=np.abs(frames[final,:,:,:3].astype(np.int16)-ref.astype(np.int16))
            r["monolithic_pixels"]=int(np.any(delta,axis=2).sum());r["monolithic_max"]=int(delta.max())
            assert delta.max()==0,(api,mode,r)
            del frames;out.unlink()
            sheet=Image.new("RGB",(960,580),(24,29,36));draw=ImageDraw.Draw(sheet)
            for i,name in enumerate(("seed","initial","direct","final")):
                x=i%2*480;y=i//2*290;sheet.paste(Image.open(p/f"{api}_{mode}_{name}.png").resize((480,270)),(x,y));draw.text((x+4,y+273),f"{api} {mode} {name}",fill="white")
            sheet.save(p/f"{api}_{mode}_compare.png")
        result[mode]=r
        print(api,mode,r,flush=True);metrics.write_text(json.dumps(result,indent=2))
    if not bench and all((p/f"{api}_{m}_final.png").exists() for m in ("Y","Z")):
        assert np.array_equal(np.asarray(Image.open(p/f"{api}_Y_final.png")),np.asarray(Image.open(p/f"{api}_Z_final.png")))
        print(api,"resident atlas single/continuous/monolithic final exact",flush=True)
