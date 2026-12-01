"""Moving GI native validation against full, uncached legacy transport."""
from pathlib import Path
import os,sys,subprocess,re,json,csv,statistics,time
import numpy as np
from PIL import Image,ImageDraw
engine=Path(__file__).resolve().parents[1];root=engine/"artifacts/project-horizon"
p=Path(os.environ.get("BLACK_GI_TWO_BOUNCE_OUTPUT",str(root/"cinematics/v98_gi_two_bounce"))).resolve()
p.mkdir(parents=True,exist_ok=True)
bench=os.environ.get("BLACK_GI_TWO_BOUNCE_BENCH")=="1"
modes=os.environ.get("BLACK_GI_TWO_BOUNCE_MODES","U,V").split(",")
assert modes and len(set(modes))==len(modes) and all(m in ("U","V") for m in modes)
n=176 if bench else 120;w,h=1280,720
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
        # Cool between consecutive runs; never override the existing thermal guard.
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
        if bench:
            states={int(s):(int(i),int(r),int(b)) for i,s,r,b in re.findall(r"GI_BENCH (\d+) serial=(\d+) revision=(\d+) building=(\d+)",log)}
            gens={int(s):(int(r),int(pu)) for s,r,pu in re.findall(r"GI_MOVE_BENCH (\d+) requested=(\d+) published=(\d+)",log)}
        else:
            states={int(i):(int(i),int(r),int(b)) for i,r,b in re.findall(r"GI_FRAME (\d+) revision=(\d+) building=(\d+)",log)}
            gens={int(s):(int(r),int(pu)) for s,r,pu in re.findall(r"GI_MOVE_FRAME (\d+) requested=(\d+) published=(\d+)",log)}
        assert len(states)==len(gens)==n
        endGen=24 if mode=="V" else 1
        assert max(r for r,pub in gens.values())==endGen
        assert all(0<=pub<=r for r,pub in gens.values())
        assert list(gens.values())[-1]==(endGen,endGen)
        assert all(a[1]<=b[1] for a,b in zip(gens.values(),list(gens.values())[1:]))
        first=min(i for k,(i,rev,build) in states.items() if gens[k][1]>0)
        final=min(i for k,(i,rev,build) in states.items() if gens[k][1]==endGen)
        start=32;last=start+(23 if mode=="V" else 0)
        assert final>=last and first>start and final<n-1
        publications=len(set(rev for i,rev,build in states.values()))-1
        if mode=="V":assert publications>=3 and first<=last
        bounces={int(i):int(order) for i,order in re.findall(r"GI_BOUNCE_FRAME (\d+) order=(\d+)",log)}
        assert len(bounces)==n and bounces[0]==1 and bounces[start-1]==2 and all(bounces[i]==2 for i in range(start,n))
        warm=min(i for i,order in bounces.items() if order==2)
        assert 0<warm<start
        r=dict(first=first,settled=final,latency_after_last_edit=final-last,publications=publications,two_bounce_warmup=warm)
        if bench:
            rows=list(csv.DictReader(out.open()));assert len(rows)==n-16
            assert all(0<=int(x["gpu_gi_ns"])<=int(x["gpu_frame_ns"]) for x in rows)
            for tag,group in [("building",[x for x in rows if states[int(x["serial"])][2]]),("settled",[x for x in rows if gens[int(x["serial"])][1]==endGen])]:
                r[tag]={k:stats([float(x[col])/scale for x in group]) for k,col,scale in [("gpu_ms","gpu_frame_ns",1e6),("cpu_ms","cpu_ms",1),("gi_ms","gpu_gi_ns",1e6),("point_ms","gpu_point_shadow_ns",1e6)]}
        else:
            assert out.stat().st_size==n*w*h*4
            frames=np.memmap(out,dtype=np.uint8,mode="r",shape=(n,h,w,4))
            assert all(np.array_equal(frames[i],frames[final]) for i in range(final,n))
            assert not np.array_equal(frames[0],frames[warm]) # extra bounce changed image
            assert all(np.array_equal(frames[i],frames[0]) for i in range(warm))
            assert all(np.array_equal(frames[i],frames[warm]) for i in range(warm,start))
            assert not np.array_equal(frames[warm],frames[last]) # direct light changed
            delta=np.abs(frames[warm,:,:,:3].astype(np.int16)-frames[0,:,:,:3].astype(np.int16))
            r["bounce_changed_pixels"]=int(np.any(delta,axis=2).sum());r["bounce_max_code"]=int(delta.max())
            assert not np.array_equal(frames[last],frames[final]) # indirect light changed
            if mode!="V":assert all(np.array_equal(frames[i],frames[start]) for i in range(start,first))
            names=[("before",0),("two_bounce",warm),("direct",last),("final",final)]
            for name,i in names:Image.fromarray(frames[i,:,:,:3]).save(p/f"{api}_{mode}_{name}.png")
            del frames;out.unlink()
            sheet=Image.new("RGB",(960,580),(24,29,36));draw=ImageDraw.Draw(sheet)
            for i,(name,_) in enumerate(names):
                x=i%2*480;y=i//2*290;sheet.paste(Image.open(p/f"{api}_{mode}_{name}.png").resize((480,270)),(x,y));draw.text((x+4,y+273),f"{api} {mode} {name}",fill="white")
            sheet.save(p/f"{api}_{mode}_compare.png")
        result[mode]=r
        print(api,mode,r,flush=True);metrics.write_text(json.dumps(result,indent=2))

    if not bench and all((p/f"{api}_{m}_final.png").exists() for m in ("U","V")):
        ref=np.asarray(Image.open(p/f"{api}_U_final.png"))
        actual=np.asarray(Image.open(p/f"{api}_V_final.png"))
        diff=np.abs(actual.astype(np.int16)-ref.astype(np.int16))
        assert diff.max()==0,(api,int(diff.max()))
        result["V"]["single_vs_motion_pixels"]=0
        baseline=np.asarray(Image.open(root/"cinematics/v96_gi_moving"/f"{api}_E_final.png"))
        delta=np.abs(actual.astype(np.int16)-baseline.astype(np.int16))
        assert delta.max()>0
        result["V"]["one_vs_two_pixels"]=int(np.any(delta,axis=2).sum())
        result["V"]["one_vs_two_max"]=int(delta.max())
        metrics.write_text(json.dumps(result,indent=2))
        print(api,"two-bounce final single vs motion exact; one-bounce difference",result["V"]["one_vs_two_pixels"],flush=True)
