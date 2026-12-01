"""Rigid geometry GI validation against uncached legacy transport."""
from pathlib import Path
import os,sys,subprocess,re,json,csv,statistics,time
import numpy as np
from PIL import Image,ImageDraw
engine=Path(__file__).resolve().parents[1];root=engine/"artifacts/project-horizon"
p=Path(os.environ.get("BLACK_GI_GEOMETRY_OUTPUT",str(root/"cinematics/v97_gi_geometry"))).resolve()
p.mkdir(parents=True,exist_ok=True)
bench=os.environ.get("BLACK_GI_GEOMETRY_BENCH")=="1"
modes=os.environ.get("BLACK_GI_GEOMETRY_MODES","H,I,J" if not bench else "H,J").split(",")
assert modes and len(set(modes))==len(modes) and all(m in ("H","I","J","K","L","M","N","O","P","Q","R","S","T","e","f") for m in modes)
async_run=any(m in ("O","P","Q","R","S","T","e","f") for m in modes)
n=(320 if bench else 176) if async_run else (144 if bench else 88);w,h=1280,720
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
            gens={int(s):(int(r),int(pu)) for s,r,pu in re.findall(r"GI_GEOMETRY_BENCH (\d+) generation=(\d+) published=(\d+)",log)}
        else:
            states={int(i):(int(i),int(r),int(b)) for i,r,b in re.findall(r"GI_FRAME (\d+) revision=(\d+) building=(\d+)",log)}
            gens={int(s):(int(r),int(pu)) for s,r,pu in re.findall(r"GI_GEOMETRY_FRAME (\d+) generation=(\d+) published=(\d+)",log)}
        assert len(states)==len(gens)==n
        if mode in ("K","L"):
            tag="GI_MOVE_BENCH" if bench else "GI_MOVE_FRAME"
            lights={int(s):(int(r),int(pu)) for s,r,pu in re.findall(tag+r" (\d+) requested=(\d+) published=(\d+)",log)}
            assert len(lights)==n and list(lights.values())[-1]==((24,24) if mode=="K" else (1,1))
        else:lights=gens
        endGen=max(r for r,pub in gens.values())
        assert (2<=endGen<=24) if mode in ("J","K","N","P","R","T","f") else endGen==1
        assert all(0<=pub<=r for r,pub in gens.values())
        assert list(gens.values())[-1]==(endGen,endGen)
        assert all(a[1]<=b[1] for a,b in zip(gens.values(),list(gens.values())[1:]))
        first=min(i for k,(i,rev,build) in states.items() if gens[k][1]>0)
        final=min(i for k,(i,rev,build) in states.items() if gens[k][1]==endGen and lights[k][0]==lights[k][1] and lights[k][1]==list(lights.values())[-1][1])
        start=8 if bench else 1;last=start+(23 if mode in ("J","K","N","P","R","T","f") else 0)
        assert final>=last and first>start and final<n-1
        publications=len(set(rev for i,rev,build in states.values()))-1
        if mode in ("J","K","N","P","R","T","f"):assert publications>=2 and (first<=last or mode in ("P","R","T","f"))
        r=dict(first=first,settled=final,latency_after_last_edit=final-last,publications=publications)
        rebuilds=[dict(frame=int(i),build_ms=float(b),upload_ms=float(u),changed=int(c),reused=int(r),refit=bool(int(f)),ratio=float(q)) for i,b,u,c,r,f,q in re.findall(r"GI_REBUILD (\d+) build=([\d.eE+-]+) upload=([\d.eE+-]+) changed=(\d+) reused=(\d+) refit=(\d+) ratio=([\d.eE+-]+)",log)]
        r["rebuilds"]=rebuilds
        if mode in ("S","T","e","f"):
            builders={int(i):int(v) for i,v in re.findall(r"GI_BVH_BUILDER (\d+) precomputed=(\d+)",log)}
            assert len(builders)==len(rebuilds)
            assert all(builders[x["frame"]]==int(not x["refit"]) for x in rebuilds)
            r["precomputed_builds"]=sum(builders.values())

        if mode in ("Q","R","S","T","e","f"):
            mask={int(i):(int(c),int(n),int(t)) for i,c,n,t in re.findall(r"GI_MASK_FRAME (\d+) cursor=(\d+) count=(\d+) transport=(\d+)",log)}
            assert len(mask)==n
            batches=[(i,c,n,t) for i,(c,n,t) in mask.items() if n]
            assert len(batches)==endGen*7 and sum(x[2] for x in batches)==endGen*112640
            assert all(x[2]<=16384 and x[3]==0 for x in batches)
            for i in range(0,len(batches),7):
                assert [x[1] for x in batches[i:i+7]]==[16384,32768,49152,65536,81920,98304,112640]
            r["mask_batches"]=len(batches)
            r["mask_max_receivers"]=max(x[2] for x in batches)
            if mode in ("e","f"):
                selective={int(i):int(v) for i,v in re.findall(r"GI_SELECTIVE_MASK (\d+) active=(\d+)",log)}
                assert len(selective)==n
                r["selective_batches"]=sum(selective[i] for i,c,nn,t in batches)
                if mode=="e":assert r["selective_batches"]==0 # cold mask
                else:assert r["selective_batches"]>=7


        if mode in ("M","N","O","P","Q","R","S","T","e","f"):
            assert len(rebuilds)==endGen+1
            assert all(x["changed"]==1 and x["reused"]==135 for x in rebuilds[1:]),rebuilds

        if mode in ("O","P","Q","R","S","T","e","f"):
            workers={int(i):(float(t),int(b),int(inst),int(auth)) for i,t,b,inst,auth in re.findall(r"GI_WORKER (\d+) launch=([\d.eE+-]+) busy=(\d+) installed=(\d+) authored=(\d+)",log)}
            assert len(workers)==n and workers[n-1][1]==0 and workers[n-1][2]==workers[n-1][3]
            assert all(x[2]<=x[3] for x in workers.values())
            assert any(x[1] for x in workers.values())
            assert len([x for x in workers.values() if x[0]>0])==endGen
            r["launch_ms"]=[x[0] for x in workers.values() if x[0]>0]
            r["worker_busy_frames"]=sum(x[1] for x in workers.values())
        if bench:
            rows=list(csv.DictReader(out.open()));assert len(rows)==n-16
            if mode in ("Q","R","S","T","e","f"):
                maskRows=[x for x in rows if mask[states[int(x["serial"])][0]][1]]
                r["mask_gpu_ms"]=stats([int(x["gpu_gi_ns"])/1e6 for x in maskRows])
                if mode=="f":
                    r["selective_mask_gpu_ms"]=stats([int(x["gpu_gi_ns"])/1e6 for x in maskRows if selective[states[int(x["serial"])][0]]])


            assert all(0<=int(x["gpu_gi_ns"])<=int(x["gpu_frame_ns"]) for x in rows)
            if mode in ("O","P","Q","R","S","T","e","f"):
                active=[x for x in rows if start<=states[int(x["serial"])][0]<=final]
                r["edit_to_settle"]={k:stats([float(x[col])/scale for x in active]) for k,col,scale in [("gpu_ms","gpu_frame_ns",1e6),("cpu_ms","cpu_ms",1)]}
            for tag,group in [("building",[x for x in rows if states[int(x["serial"])][2]]),("settled",[x for x in rows if gens[int(x["serial"])][1]==endGen])]:
                r[tag]={k:stats([float(x[col])/scale for x in group]) for k,col,scale in [("gpu_ms","gpu_frame_ns",1e6),("cpu_ms","cpu_ms",1),("gi_ms","gpu_gi_ns",1e6),("point_ms","gpu_point_shadow_ns",1e6)]}
        else:
            assert out.stat().st_size==n*w*h*4
            frames=np.memmap(out,dtype=np.uint8,mode="r",shape=(n,h,w,4))
            assert all(np.array_equal(frames[i],frames[final]) for i in range(final,n))
            # Off-camera occluders may leave direct raster unchanged.
            direct=np.abs(frames[0,:,:,:3].astype(np.int16)-frames[last,:,:,:3].astype(np.int16))
            indirect=np.abs(frames[last,:,:,:3].astype(np.int16)-frames[final,:,:,:3].astype(np.int16))
            r["direct_changed_pixels"]=int(np.any(direct,axis=2).sum())
            r["indirect_changed_pixels"]=int(np.any(indirect,axis=2).sum())
            r["indirect_max_code"]=int(indirect.max())
            assert r["indirect_changed_pixels"]>0 # visible GI responds to occluder motion
            if mode not in ("J","K","N","P","R","T","f"):assert all(np.array_equal(frames[i],frames[start]) for i in range(start,first))
            names=[("before",0),("direct",last),("first",first),("final",final)]
            for name,i in names:Image.fromarray(frames[i,:,:,:3]).save(p/f"{api}_{mode}_{name}.png")
            del frames;out.unlink()
            sheet=Image.new("RGB",(960,580),(24,29,36));draw=ImageDraw.Draw(sheet)
            for i,(name,_) in enumerate(names):
                x=i%2*480;y=i//2*290;sheet.paste(Image.open(p/f"{api}_{mode}_{name}.png").resize((480,270)),(x,y));draw.text((x+4,y+273),f"{api} {mode} {name}",fill="white")
            sheet.save(p/f"{api}_{mode}_compare.png")
        result[mode]=r
        print(api,mode,r,flush=True);metrics.write_text(json.dumps(result,indent=2))
    if not bench and all((p/f"{api}_{m}_final.png").exists() for m in ("H","I","J")):
        ref=np.asarray(Image.open(p/f"{api}_I_final.png"))
        for mode in ("H","J"):
            actual=np.asarray(Image.open(p/f"{api}_{mode}_final.png"))
            diff=np.abs(actual.astype(np.int16)-ref.astype(np.int16))
            assert diff.max()==0,(api,mode,int(diff.max()))
            result[mode]["oracle_pixels"]=0;result[mode]["oracle_max"]=0
        metrics.write_text(json.dumps(result,indent=2))
        print(api,"geometry native final exact H/I/J",flush=True)
    if not bench and all((p/f"{api}_{m}_final.png").exists() for m in ("K","L")):
        ref=np.asarray(Image.open(p/f"{api}_L_final.png"))
        actual=np.asarray(Image.open(p/f"{api}_K_final.png"))
        diff=np.abs(actual.astype(np.int16)-ref.astype(np.int16))
        assert diff.max()==0,(api,int(diff.max()))
        result["K"]["oracle_pixels"]=0;result["K"]["oracle_max"]=0
        metrics.write_text(json.dumps(result,indent=2))
        print(api,"combined light + geometry final exact K/L",flush=True)

    if not bench and any(m in ("M","N","O","P","Q","R","S","T","e","f") for m in modes):
        for mode in modes:
            if mode not in ("M","N","O","P","Q","R","S","T","e","f"):continue
            refpath=root/"cinematics/v97_gi_geometry_verified"/f"{api}_I_final.png"
            ref=np.asarray(Image.open(refpath))
            actual=np.asarray(Image.open(p/f"{api}_{mode}_final.png"))
            diff=np.abs(actual.astype(np.int16)-ref.astype(np.int16))
            result[mode]["oracle_pixels"]=int(np.any(diff,axis=2).sum())
            result[mode]["oracle_max"]=int(diff.max())
            assert diff.max()==0,(api,mode,int(diff.max()))
        metrics.write_text(json.dumps(result,indent=2))
        print(api,"cached geometry final exact vs uncached I",flush=True)
