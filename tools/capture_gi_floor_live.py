"""Native on/off camera captures of static floor-chart GI; same chart across APIs."""
import os,sys,subprocess,json
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw
engine=Path(__file__).resolve().parents[1];root=engine/"artifacts/project-horizon"
folder=root/"cinematics/v85_gi_floor_live";folder.mkdir(exist_ok=True)
poses="HORIZON_CAMERA_V1 3\n7.5 34.8 -17.8 7.5 33.3 -14.55\n2.2 34.31 -0.2 7.5 33.8 1\n2.2 34.31 -0.2 5.5 32.76 1\n"
cam=folder/"camera.txt"
if not cam.exists():cam.write_text(poses)
assert cam.read_text()==poses
for api in sys.argv[1:] or ["vulkan"]:
    rows={}
    for mode in ("off","on"):
        temp=float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip())
        print(api,mode,"preflight",temp,flush=True);assert temp<78
        env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
        env.update(BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1")
        if mode=="on":env["BLACK_HORIZON_MANIFEST_GI_FLOOR"]="1"
        raw=folder/(api+"_"+mode+".rgba");assert not raw.exists()
        r=subprocess.run([str(engine/"build/Release/project_horizon_manifest_capture.exe"),str(root),str(root/"scenes/v57_packed_normal/scene.txt"),str(raw),api,"prepared","720p","physicalfast","wide4x",str(cam)],env=env,cwd=engine,capture_output=True,text=True,timeout=260)
        (folder/(api+"_"+mode+".log")).write_text(r.stdout+r.stderr)
        print(r.stdout[-2500:],r.stderr[-1500:],flush=True)
        assert r.returncode==0 and raw.stat().st_size==3*1280*720*4
        with raw.open("rb") as f:
            for i in range(3):Image.frombytes("RGBA",(1280,720),f.read(1280*720*4)).convert("RGB").save(folder/f"{api}_{mode}_{i}.png")
        raw.unlink()
    sheet=Image.new("RGB",(1280,3*384),(24,29,36));d=ImageDraw.Draw(sheet)
    for i in range(3):
        a=Image.open(folder/f"{api}_off_{i}.png");b=Image.open(folder/f"{api}_on_{i}.png")
        dif=np.asarray(b,dtype=np.int16)-np.asarray(a,dtype=np.int16)
        changed=np.any(dif!=0,axis=2)
        yy,xx=np.where(changed)
        rows[str(i)]={"changed":int(changed.sum()),"mae":float(abs(dif).mean()),"max":int(abs(dif).max()),"bbox":[int(xx.min()),int(yy.min()),int(xx.max()),int(yy.max())] if len(xx) else None}
        for j,img in enumerate((a,b)):
            sheet.paste(img.resize((640,360)),(640*j,384*i));d.text((640*j+5,384*i+363),f"{api} view {i} GI "+("off" if j==0 else "on"),fill="white")
    sheet.save(folder/(api+"_compare.png"));(folder/(api+"_metrics.json")).write_text(json.dumps(rows,indent=2));print(api,rows,flush=True)
    assert rows["0"]["changed"]==0 and rows["1"]["changed"]>0 and rows["2"]["changed"]>0
