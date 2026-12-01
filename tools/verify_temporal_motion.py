"""Capture a real temporal sequence and compare to an existing no-history reference."""
import argparse,subprocess,os,json,re
from pathlib import Path
from PIL import Image,ImageDraw
import numpy as np
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("reference",type=Path)
parser.add_argument("output",type=Path)
args=parser.parse_args()
engine=Path(__file__).resolve().parents[1];root=engine/"artifacts/project-horizon"
ref=args.reference.resolve(strict=True);out=args.output.resolve();out.mkdir(parents=True,exist_ok=False)
cam=ref/"camera.txt";n=int(cam.read_text().splitlines()[0].split()[1]);assert n==14
env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
env.update(BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",BLACK_HORIZON_MANIFEST_GI_WORLD="2",BLACK_HORIZON_MANIFEST_FILMIC="1",BLACK_HORIZON_MANIFEST_LOCAL_REFLECTION="1",BLACK_ENGINE_HDR_EXPOSURE="0.18",BLACK_HORIZON_MANIFEST_TEMPORAL="1")
temp=float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip())
if temp>=72:raise RuntimeError("GPU too warm")
raw=out/"on.rgba";cmd=[str(engine/"build/Release/project_horizon_manifest_capture.exe"),str(root),str(root/"scenes/v60_reflection_lab/scene.txt"),str(raw),"vulkan","prepared","720p","physicalfast","wide4x",str(cam)]
p=subprocess.run(cmd,cwd=engine,env=env,capture_output=True,text=True,timeout=240)
(out/"on.log").write_text(p.stdout+p.stderr);p.check_returncode();assert raw.stat().st_size==n*1280*720*4
history=[int(x) for x in re.findall(r"TEMPORAL_FRAME \d+ history=(\d+)",p.stdout)]
assert history==[0]+[1]*10+[0,1,1]
f=np.memmap(raw,mode="r",dtype=np.uint8,shape=(n,720,1280,4))
rows=[]
for i in range(n):
    b=np.array(f[i,:,:,:3]);Image.fromarray(b).save(out/f"on_{i:02}.png")
    a=np.asarray(Image.open(ref/f"off_{i:02}.png"),dtype=np.int16);b=b.astype(np.int16)
    d=np.abs(a-b)
    row=dict(frame=i,history=history[i],changed_pixels=int(np.any(d!=0,axis=2).sum()),max_delta=int(d.max()),mae=float(d.mean()),delta_gt_32=int((d.max(2)>32).sum()))
    rows.append(row)
    if not history[i]:assert row["changed_pixels"]==0
    if i in (0,7,10,11,13):
        im=Image.new("RGB",(1280,744));dr=ImageDraw.Draw(im)
        for k,(label,v) in enumerate(zip(["Temporal off","Reactive temporal","Difference x8","Difference x32"],(a,b,np.clip(d*8,0,255),np.clip(d*32,0,255)))):
            x=k%2*640;y=k//2*372;im.paste(Image.fromarray(v.astype("uint8")).resize((640,360)),(x,y+12));dr.text((x+4,y),label,fill="white")
        im.save(out/f"comparison_{i:02}.png")
del f;raw.unlink()
(out/"metrics.json").write_text(json.dumps(rows,indent=2));print(json.dumps(rows),flush=True)
