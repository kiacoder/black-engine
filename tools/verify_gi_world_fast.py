"""Chart-free world GI reference and certified-clear raster comparison."""
from pathlib import Path
import os,sys,subprocess,re,json,time,csv,statistics
import numpy as np
from PIL import Image,ImageDraw
engine=Path(__file__).resolve().parents[1];root=engine/"artifacts/project-horizon"
p=Path(os.environ.get("BLACK_GI_WORLD_OUTPUT",str(root/"cinematics/v99_gi_world"))).resolve();p.mkdir(parents=True,exist_ok=True)
bench=os.environ.get("BLACK_GI_WORLD_BENCH")=="1"
resolution=os.environ.get("BLACK_GI_WORLD_RES","360p");w,h=(640,360) if resolution=="360p" else (1280,720)
cam=p/"camera.txt"
def temp():return float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip())
def stats(xs):
    a=sorted(xs);return dict(n=len(a),median=statistics.median(a),p95=a[int(.95*(len(a)-1))],max=max(a),above8333=sum(x>8.33333333 for x in a))
for api in sys.argv[1:] or ["vulkan"]:
    metrics=p/f"{api}_metrics.json";assert not metrics.exists()
    result={}
    for mode in ("0","1","2","3","4"):
        n=64 if bench else (32 if mode in ("3","4") else 4)
        cam.write_text(f"HORIZON_CAMERA_V1 {n}\n"+"2.2 34.31 -0.2 7.5 33.8 1\n"*n)
        t=temp()
        for _ in range(12):
            if t<72:break
            time.sleep(3);t=temp()
        assert t<78;print(api,mode,"preflight",t,flush=True)
        env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
        env.update(BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1")
        if mode!="0":env["BLACK_HORIZON_MANIFEST_GI_WORLD"]=mode
        if mode=="2":env["BLACK_HORIZON_MANIFEST_GI_WORLD_FAST_UNKNOWN"]="1"
        if bench:env["BLACK_HORIZON_MANIFEST_BENCH"]="1"
        stem=p/f"{api}_{mode}";out=stem.with_suffix(".csv" if bench else ".rgba")
        assert not out.exists() and not stem.with_suffix(".log").exists()
        proc=subprocess.run([str(engine/"build/Release/project_horizon_manifest_capture.exe"),str(root),str(root/"scenes/v57_packed_normal/scene.txt"),str(out),api,"prepared",resolution,"physicalfast","wide4x",str(cam)],env=env,cwd=engine,capture_output=True,text=True,timeout=360)
        log=proc.stdout+proc.stderr;stem.with_suffix(".log").write_text(log)
        if mode in ("3","4"):
            revisions=[int(x) for x in re.findall(r"GI_WORLD_LIVE_FRAME \d+ revision=(\d+)",log)]
            assert revisions and max(revisions)>=(2 if mode=="4" else 1),log[-3000:]
            if mode=="4":assert "GI_WORLD_LIGHT_EDIT" in log
        if proc.returncode:print(log[-3000:],flush=True);raise RuntimeError(proc.returncode)
        r={}
        if bench:
            rows=list(csv.DictReader(out.open()));assert len(rows)==n-16
            r["gpu_ms"]=stats([int(x["gpu_frame_ns"])/1e6 for x in rows]);r["cpu_ms"]=stats([float(x["cpu_ms"]) for x in rows])
        else:
            assert out.stat().st_size==n*w*h*4
            frames=np.memmap(out,dtype=np.uint8,mode="r",shape=(n,h,w,4))
            Image.fromarray(frames[-1,:,:,:3]).save(stem.with_suffix(".png"))
            del frames
        result[mode]=r;print(api,mode,r,flush=True)
    if not bench:
        a,b,c=[np.asarray(Image.open(p/f"{api}_{m}.png")).astype(np.int16) for m in ("0","1","2")]
        d=np.abs(b-c);added=b-a
        result["2"].update(reference_pixels=int(np.any(d,axis=2).sum()),reference_max=int(d.max()),changed_pixels=int(np.any(added,axis=2).sum()),max_added=int(added.max()))
        assert added.max()>0,result
        sheet=Image.new("RGB",(w*2,(h+20)*2),(24,29,36));draw=ImageDraw.Draw(sheet)
        for i,(name,im) in enumerate([("No GI",a),("Exact visibility",b),("Certified clear",c),("Added GI amplified x3",np.clip(added*3,0,255))]):
            x=i%2*w;y=i//2*(h+20);sheet.paste(Image.fromarray(im.astype(np.uint8)),(x,y));draw.text((x+4,y+h+3),name,fill="white")
        sheet.save(p/f"{api}_compare.png")
        live=np.asarray(Image.open(p/f"{api}_3.png")).astype(np.int16)
        edited=np.asarray(Image.open(p/f"{api}_4.png")).astype(np.int16)
        live_delta=np.abs(live-c);edit_delta=np.abs(edited-live)
        result["3"]={"static_reference_pixels":int(np.any(live_delta,axis=2).sum()),"static_reference_max":int(live_delta.max())}
        result["4"]={"light_edit_pixels":int(np.any(edit_delta,axis=2).sum()),"light_edit_max":int(edit_delta.max())}
        assert live_delta.max()==0 and edit_delta.max()>0,result
        for mode in ("0","1","2","3","4"):(p/f"{api}_{mode}.rgba").unlink()
    metrics.write_text(json.dumps(result,indent=2));print(api,"verified",result,flush=True)
