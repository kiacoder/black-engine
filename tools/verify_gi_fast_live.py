"""Verify optimized and rapid-edit render paths against independent v91 references."""
from pathlib import Path
import os,sys,subprocess,re,json
import numpy as np
from PIL import Image,ImageDraw
engine=Path(__file__).resolve().parents[1];root=engine/"artifacts/project-horizon"
p=Path(os.environ.get("BLACK_GI_CAPTURE_OUTPUT",str(root/"cinematics/v92_gi_fast_live"))).resolve();p.mkdir(parents=True,exist_ok=True)
modes=tuple(os.environ.get("BLACK_GI_CAPTURE_MODES","6,7").split(","))
if not modes or len(set(modes))!=len(modes) or any(m not in ("6","7","8","9","A","B","C","D") for m in modes):
    raise ValueError("BLACK_GI_CAPTURE_MODES must be a unique comma-separated subset of 6,7,8,9,A,B,C,D")
prior=root/"cinematics/v91_gi_live_update"
pose="2.2 34.31 -0.2 7.5 33.8 1\n";w,h=1280,720
for api in sys.argv[1:] or ["vulkan"]:
    result={}
    if (p/f"{api}_metrics.json").exists():raise FileExistsError(f"Existing metrics: {api}; use a fresh output directory")
    for mode in modes:
        rapid=mode in ("7","9","B","D");temporal=mode in ("C","D");n=72 if temporal or mode in ("8","9","A","B") else 52 if rapid else 44
        t=float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip())
        print(api,mode,"preflight",t,flush=True);assert t<78
        env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
        env.update(BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",BLACK_HORIZON_MANIFEST_GI_ROOM=mode)
        cam=p/f"camera_{mode}.txt";cam.write_text(f"HORIZON_CAMERA_V1 {n}\n"+pose*n)
        raw=p/f"{api}_{mode}.rgba";assert not raw.exists() and not (p/f"{api}_{mode}.log").exists()
        proc=subprocess.run([str(engine/"build/Release/project_horizon_manifest_capture.exe"),str(root),str(root/"scenes/v57_packed_normal/scene.txt"),str(raw),api,"prepared","720p","physicalfast","wide4x",str(cam)],env=env,cwd=engine,capture_output=True,text=True,timeout=360)
        log=proc.stdout+proc.stderr;(p/f"{api}_{mode}.log").write_text(log);print(log[-2200:],flush=True)
        assert proc.returncode==0 and raw.stat().st_size==n*w*h*4
        frames=np.memmap(raw,dtype=np.uint8,mode="r",shape=(n,h,w,4))
        states=[(int(i),int(rev),int(build)) for i,rev,build in re.findall(r"GI_FRAME (\d+) revision=(\d+) building=(\d+)",log)]
        assert len(states)==n and states[0]==(0,0,0)
        final_rev=3 if rapid else 1
        switches=[i for i,rev,build in states if rev==final_rev];assert switches
        first=switches[0]
        last_edit=17 if rapid else 1
        assert all(rev==states[last_edit][1] for i,rev,build in states if last_edit<=i<first)
        assert all(rev==final_rev for i,rev,build in states if i>=first)
        if mode not in ("8","9","A","B"):assert all(rev==0 for i,rev,build in states if i<first)
        assert first>last_edit and first<n-1
        pending=frames[last_edit].copy()
        assert all(np.array_equal(frames[i],pending) for i in range(last_edit,first))
        end=first
        if temporal:
            steps={int(i):(int(s),int(t)) for i,s,t in re.findall(r"GI_BLEND_FRAME (\d+) step=(\d+) total=(\d+)",log)}
            assert len(steps)==n and all(t==16 for s,t in steps.values())
            end=first+15
            assert end<n-1 and all(steps[i][0]==i-first+1 for i in range(first,end+1))
            assert all(steps[i][0]==16 for i in range(end,n))
            # Compare mean image distances to both endpoints. Shader radiance
            # interpolation itself is verified in the full-table GPU test.
            start=frames[first-1,:,:,:3].astype(np.int16)
            goal=frames[end,:,:,:3].astype(np.int16)
            distances=[float(np.abs(frames[i,:,:,:3].astype(np.int16)-goal).mean()) for i in range(first,end+1)]
            assert distances[0]>0 and distances[-1]==0 and len(set(distances))>=8
            assert all(b<=a+1e-5 for a,b in zip(distances,distances[1:]))
            assert float(np.abs(start-goal).mean())>=distances[0]
        published=frames[end].copy()
        assert all(np.array_equal(frames[i],published) for i in range(end,n))
        base=np.asarray(Image.open(prior/f"{api}_before.png"))
        assert np.array_equal(frames[0,:,:,:3],base)
        ref=np.asarray(Image.open(prior/f"{api}_control.png"),dtype=np.int16)
        diff=abs(published[:,:,:3].astype(np.int16)-ref)
        assert diff.max()<=1
        prior_pending=np.asarray(Image.open(prior/f"{api}_pending.png"))
        if states[last_edit][1]==0:assert np.array_equal(pending[:,:,:3],prior_pending)
        result[mode]=dict(publish_frame=first,latency_frames=first-last_edit,revision=final_rev,pending_exact=first-last_edit,published_exact=n-end,blend_end=end,oracle_max=int(diff.max()),oracle_mae=float(diff.mean()),oracle_pixels=int(np.any(diff!=0,axis=2).sum()),states=states)
        names=[("before",0),("pending",last_edit),("published",end),("final",n-1)]
        if temporal:names.extend([("blend_start",first),("blend_mid",first+7)])
        if rapid:names.extend([("edit1",1),("edit2",5)])
        for name,i in names:Image.fromarray(frames[i,:,:,:3]).save(p/f"{api}_{mode}_{name}.png")
        del frames;raw.unlink()
        sheet=Image.new("RGB",(1280,768),(24,29,36));draw=ImageDraw.Draw(sheet)
        for i,name in enumerate(("pending","blend_start","blend_mid","published") if temporal else ("before","pending","published","final")):
            x=i%2*640;y=i//2*384;sheet.paste(Image.open(p/f"{api}_{mode}_{name}.png").resize((640,360)),(x,y));draw.text((x+5,y+363),f"{api} mode{mode} {name}",fill="white")
        sheet.save(p/f"{api}_{mode}_compare.png")
        print(api,mode,{k:v for k,v in result[mode].items() if k!="states"},flush=True)
    (p/f"{api}_metrics.json").write_text(json.dumps(result,indent=2))
