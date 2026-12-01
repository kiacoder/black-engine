"""Compare v86 live room charts against v85 GI-off and floor-only camera controls."""
from pathlib import Path
import os,sys,subprocess,json
import numpy as np
from PIL import Image,ImageDraw
engine=Path(__file__).resolve().parents[1];root=engine/"artifacts/project-horizon"
old=root/"cinematics/v85_gi_floor_live";p=root/"cinematics/v86_gi_room_live";p.mkdir(exist_ok=True)
cam=old/"camera.txt"
for api in sys.argv[1:] or ["vulkan"]:
    for mode in (["off","room"] if api=="vulkan" else ["room"]):
        temp=float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip());print(api,mode,"preflight",temp,flush=True);assert temp<78
        env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
        env.update(BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1")
        if mode=="room":env["BLACK_HORIZON_MANIFEST_GI_ROOM"]="1"
        raw=p/(api+"_"+mode+".rgba");assert not raw.exists() and not (p/f"{api}_{mode}_0.png").exists()
        r=subprocess.run([str(engine/"build/Release/project_horizon_manifest_capture.exe"),str(root),str(root/"scenes/v57_packed_normal/scene.txt"),str(raw),api,"prepared","720p","physicalfast","wide4x",str(cam)],env=env,cwd=engine,capture_output=True,text=True,timeout=360)
        (p/(api+"_"+mode+".log")).write_text(r.stdout+r.stderr);print(r.stdout[-2500:],r.stderr[-1500:],flush=True)
        assert r.returncode==0 and raw.stat().st_size==3*1280*720*4
        with raw.open("rb") as f:
            for i in range(3):Image.frombytes("RGBA",(1280,720),f.read(1280*720*4)).convert("RGB").save(p/f"{api}_{mode}_{i}.png")
        raw.unlink()
    rows={};sheet=Image.new("RGB",(1536,3*312),(24,29,36));d=ImageDraw.Draw(sheet)
    for i in range(3):
        off=Image.open(old/f"{api}_off_{i}.png");floor=Image.open(old/f"{api}_on_{i}.png");room=Image.open(p/f"{api}_room_{i}.png")
        if api=="vulkan":assert off.tobytes()==Image.open(p/f"{api}_off_{i}.png").tobytes(),"default regression"
        diff=np.asarray(room,dtype=np.int16)-np.asarray(off,dtype=np.int16);prev=np.asarray(floor,dtype=np.int16)-np.asarray(off,dtype=np.int16)
        rows[str(i)]={"changed":int(np.any(diff!=0,axis=2).sum()),"mae":float(abs(diff).mean()),"max":int(abs(diff).max()),"newly_changed":int((np.any(diff!=0,axis=2)&~np.any(prev!=0,axis=2)).sum())}
        for j,img in enumerate((off,floor,room)):
            sheet.paste(img.resize((512,288)),(512*j,312*i));d.text((512*j+5,312*i+291),f"{api} view {i} "+["GI off","v85 floor","v86 room"][j],fill="white")
    sheet.save(p/(api+"_compare.png"));(p/(api+"_metrics.json")).write_text(json.dumps(rows,indent=2));print(api,rows,flush=True)
    assert rows["0"]["changed"]==0 and rows["1"]["changed"]>0 and rows["2"]["changed"]>0
