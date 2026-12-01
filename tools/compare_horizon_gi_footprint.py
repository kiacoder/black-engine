"""Compare experimental GI footprint against the saved pre-experiment renderer."""
from pathlib import Path
import os,subprocess,json
from PIL import Image,ImageDraw
import numpy as np
root=Path.cwd()/"artifacts/project-horizon";out=root/"cinematics/v63_gi_footprint_experiment";out.mkdir(exist_ok=False)
cam=root/"cinematics/v63_bug_audit/camera.txt"
env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
env.update(BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",BLACK_HORIZON_MANIFEST_GI_WORLD="2",BLACK_HORIZON_MANIFEST_GI_CANDIDATES="3",BLACK_HORIZON_MANIFEST_LOCAL_REFLECTION="1",BLACK_HORIZON_MANIFEST_FILMIC="1",BLACK_HORIZON_MANIFEST_SPATIAL_AA="1",BLACK_ENGINE_HDR_EXPOSURE="0.18")
env["PATH"]=str(Path.cwd()/"build/Release")+os.pathsep+env.get("PATH","")
for name,exe in [("before",root/"analysis/gi_quality_v31_operations_checkpoint/pre_gi_filter_capture.exe"),("after",Path.cwd()/"build/Release/project_horizon_manifest_capture.exe")]:
    raw=out/(name+".rgba")
    p=subprocess.run([str(exe),str(root),str(root/"scenes/v63_operations_repaired/scene.txt"),str(raw),"vulkan","prepared","720p","physicalfast","wide4x",str(cam)],env=env,capture_output=True,text=True,timeout=120)
    (out/(name+".log")).write_text(p.stdout+p.stderr);p.check_returncode();assert raw.stat().st_size==6*1280*720*4
    f=np.memmap(raw,mode="r",dtype=np.uint8,shape=(6,720,1280,4))
    for i in range(3):Image.fromarray(np.array(f[i*2+1,:,:,:3])).save(out/f"{name}_{i}.png")
    del f;raw.unlink()
    print(name,"passed",flush=True)
rows=[]
for i in range(3):
    a,b=[np.asarray(Image.open(out/f"{k}_{i}.png"),dtype=np.int16) for k in ("before","after")]
    d=np.abs(a-b)
    rows.append(dict(view=i,changed=int(np.any(d!=0,axis=2).sum()),mae=float(d.mean()),peak=int(d.max())))
    sheet=Image.new("RGB",(1280,768));draw=ImageDraw.Draw(sheet)
    for k,(label,img) in enumerate(zip(("Before","Footprint candidate","Difference x8","Difference x32"),(a,b,np.clip(d*8,0,255),np.clip(d*32,0,255)))):
        x=k%2*640;y=k//2*384;sheet.paste(Image.fromarray(img.astype("uint8")).resize((640,360)),(x,y+24));draw.text((x+4,y+4),label,fill="white")
    sheet.save(out/f"comparison_{i}.png")
(out/"metrics.json").write_text(json.dumps(rows,indent=2));print(rows)
