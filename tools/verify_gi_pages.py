"""Verify renderer-integrated GI page-set replacement, not camera auto-streaming."""
from pathlib import Path
import os,sys,subprocess,re,json,time
import numpy as np
from PIL import Image,ImageDraw
engine=Path(__file__).resolve().parents[1];root=engine/"artifacts/project-horizon"
p=Path(os.environ.get("BLACK_GI_PAGE_OUTPUT",str(root/"cinematics/v99_gi_pages"))).resolve()
p.mkdir(parents=True,exist_ok=True)
n=240;w,h=1280,720
mode=os.environ.get("BLACK_GI_PAGE_MODE","a");assert mode in ("a","b")
cam=p/"camera.txt";cam.write_text(f"HORIZON_CAMERA_V1 {n}\n"+"2.2 34.31 -0.2 7.5 33.8 1\n"*n)
def temp():return float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip())
for api in sys.argv[1:] or ["vulkan"]:
    metrics=p/f"{api}_metrics.json";stem=p/api;out=stem.with_suffix(".rgba")
    assert not metrics.exists() and not out.exists() and not stem.with_suffix(".log").exists()
    t=temp()
    for _ in range(12):
        if t<72:break
        time.sleep(3);t=temp()
    assert t<78;print(api,"paging preflight",t,flush=True)
    env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
    env.update(BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",BLACK_HORIZON_MANIFEST_GI_ROOM=mode)
    proc=subprocess.run([str(engine/"build/Release/project_horizon_manifest_capture.exe"),str(root),str(root/"scenes/v57_packed_normal/scene.txt"),str(out),api,"prepared","720p","physicalfast","wide4x",str(cam)],env=env,cwd=engine,capture_output=True,text=True,timeout=360)
    log=proc.stdout+proc.stderr;stem.with_suffix(".log").write_text(log)
    if proc.returncode:print(log[-3000:],flush=True);raise RuntimeError(proc.returncode)
    epochs=[int(e) for i,e in re.findall(r"GI_PAGE_FRAME (\d+) epoch=(\d+)",log)]
    states=[(int(r),int(c),int(v),int(b)) for i,r,c,v,b in re.findall(r"GI_ATLAS_FRAME (\d+) resident=(\d+) completed=(\d+) revision=(\d+) building=(\d+)",log)]
    assert len(epochs)==len(states)==n and epochs[0]==0 and epochs[-1]==2
    first=next(i for i,s in enumerate(states) if s[2]==1);evict=epochs.index(1);restore=epochs.index(2)
    assert first<80<evict<150<restore<n-1
    assert all(r==(1 if evict<=i<restore else 2) for i,(r,c,v,b) in enumerate(states))
    assert all(v==(0 if i<first else 1 if i<evict else 2 if i<restore else 3) for i,(r,c,v,b) in enumerate(states))
    assert out.stat().st_size==n*w*h*4
    frames=np.memmap(out,dtype=np.uint8,mode="r",shape=(n,h,w,4))
    for a,b in [(0,first),(first,evict),(evict,restore),(restore,n)]:
        assert all(np.array_equal(frames[i],frames[a]) for i in range(a,b))
    assert np.array_equal(frames[first],frames[restore]) and not np.array_equal(frames[first],frames[evict])
    ref=np.asarray(Image.open(root/"cinematics/v98_gi_two_bounce"/f"{api}_U_two_bounce.png"))
    delta=np.abs(ref.astype(np.int16)-frames[restore,:,:,:3].astype(np.int16))
    assert delta.max()==0,(api,int(delta.max()))
    affected=int(np.any(frames[first,:,:,:3]!=frames[evict,:,:,:3],axis=2).sum())
    sheet=Image.new("RGB",(960,580),(24,29,36));draw=ImageDraw.Draw(sheet)
    for i,(name,at) in enumerate([("full",first),("pending",80),("evicted",evict),("restored",restore)]):
        im=Image.fromarray(frames[at,:,:,:3]);im.save(p/f"{api}_{name}.png")
        x=i%2*480;y=i//2*290;sheet.paste(im.resize((480,270)),(x,y));draw.text((x+4,y+273),f"{api} {name} frame {at}",fill="white")
    sheet.save(p/f"{api}_compare.png");del frames;out.unlink()
    r=dict(initial=first,evicted=evict,restored=restore,eviction_latency=evict-80,restore_latency=restore-150,
           changed_pixels=affected,restored_pixels=0,monolithic_pixels=0,stage_ms=[float(ms) for ms in re.findall(r"GI_PAGE_STAGE \d+ ms=([\d.eE+-]+)",log)])
    r["io"]=[dict(frame=int(i),bytes=int(b),ms=float(t)) for i,b,t in re.findall(r"GI_PAGE_IO (\d+) bytes=(\d+) ms=([\d.eE+-]+)",log)]
    if mode=="b":assert len(r["io"])==2 and len(r["stage_ms"])==2
    metrics.write_text(json.dumps(r,indent=2));print(api,r,flush=True)
