"""Native renderer dynamic light sequence and independent static half-light control."""
from pathlib import Path
import os,sys,subprocess,re,json
import numpy as np
from PIL import Image,ImageDraw
engine=Path(__file__).resolve().parents[1];root=engine/"artifacts/project-horizon"
p=root/"cinematics/v91_gi_live_update";p.mkdir(exist_ok=True)
pose="2.2 34.31 -0.2 7.5 33.8 1\n";w,h=1280,720
for api in sys.argv[1:] or ["vulkan"]:
    outputs={}
    for mode,n in (("4",44),("5",2)):
        t=float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip())
        print(api,mode,"preflight",t,flush=True);assert t<78
        env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
        env.update(BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",BLACK_HORIZON_MANIFEST_GI_ROOM=mode)
        cam=p/f"camera_{mode}.txt";cam.write_text(f"HORIZON_CAMERA_V1 {n}\n"+pose*n)
        raw=p/f"{api}_{mode}.rgba";assert not raw.exists() and not (p/f"{api}_{mode}.log").exists()
        proc=subprocess.run([str(engine/"build/Release/project_horizon_manifest_capture.exe"),str(root),str(root/"scenes/v57_packed_normal/scene.txt"),str(raw),api,"prepared","720p","physicalfast","wide4x",str(cam)],env=env,cwd=engine,capture_output=True,text=True,timeout=360)
        log=proc.stdout+proc.stderr;(p/f"{api}_{mode}.log").write_text(log);print(log[-4000:],flush=True)
        assert proc.returncode==0 and raw.stat().st_size==n*w*h*4
        frames=np.memmap(raw,dtype=np.uint8,mode="r",shape=(n,h,w,4))
        if mode=="4":
            states=[(int(i),int(rev),int(build)) for i,rev,build in re.findall(r"GI_FRAME (\d+) revision=(\d+) building=(\d+)",log)]
            assert len(states)==n and states[0]==(0,0,0)
            switches=[i for i,rev,build in states if rev==1]
            assert switches and all(rev==0 for i,rev,build in states if i<switches[0])
            first=switches[0];assert first>1 and first<n-1
            old=frames[1].copy();new=frames[first].copy()
            old_exact=sum(np.array_equal(frames[i],old) for i in range(1,first))
            new_exact=sum(np.array_equal(frames[i],new) for i in range(first,n))
            assert old_exact==first-1 and new_exact==n-first
            outputs["states"]=states;outputs["first"]=first;outputs["old_exact"]=old_exact;outputs["new_exact"]=new_exact
            for name,i in [("before",0),("pending",1),("last_pending",first-1),("published",first),("final",n-1)]:
                Image.fromarray(frames[i,:,:,:3]).save(p/f"{api}_{name}.png")
        else:
            assert np.array_equal(frames[0],frames[1])
            Image.fromarray(frames[1,:,:,:3]).save(p/f"{api}_control.png")
        del frames;raw.unlink()
    a=np.asarray(Image.open(p/f"{api}_published.png"),dtype=np.int16);b=np.asarray(Image.open(p/f"{api}_control.png"),dtype=np.int16)
    q=np.asarray(Image.open(p/f"{api}_pending.png"),dtype=np.int16)
    diff=np.abs(a-b);outputs.update(oracle_mae=float(diff.mean()),oracle_max=int(diff.max()),oracle_over2=int(np.any(diff>2,axis=2).sum()),published_changed=int(np.any(a!=q,axis=2).sum()),published_brighter=int(np.any(a>q,axis=2).sum()))
    assert outputs["oracle_mae"]<=.5 and outputs["oracle_over2"]<=w*h*.01 and outputs["published_changed"]>0
    sheet=Image.new("RGB",(1280,768),(24,29,36));draw=ImageDraw.Draw(sheet)
    for i,name in enumerate(("before","pending","published","control")):
        x=i%2*640;y=i//2*384;sheet.paste(Image.open(p/f"{api}_{name}.png").resize((640,360)),(x,y));draw.text((x+5,y+363),api+" "+name,fill="white")
    sheet.save(p/f"{api}_compare.png");(p/f"{api}_metrics.json").write_text(json.dumps(outputs,indent=2));print(api,{k:v for k,v in outputs.items() if k!="states"},flush=True)
