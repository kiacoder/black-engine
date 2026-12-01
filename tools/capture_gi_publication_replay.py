"""Static replay of the GPU-published half-light cache in actual PBR camera views.
Direct lighting is deliberately unchanged. Not an asynchronous renderer update.
"""
from pathlib import Path
import os,sys,subprocess,json
import numpy as np
from PIL import Image,ImageDraw
engine=Path(__file__).resolve().parents[1];root=engine/"artifacts/project-horizon"
old=root/"cinematics/v85_gi_floor_live";prior=root/"cinematics/v87_gi_furniture_live"
p=root/"cinematics/v90_gi_publication_replay";p.mkdir(exist_ok=True)
for api in sys.argv[1:] or ["vulkan"]:
    temp=float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip())
    print(api,"preflight",temp,flush=True);assert temp<78
    env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
    env.update(BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",BLACK_HORIZON_MANIFEST_GI_ROOM="3")
    raw=p/(api+".rgba");assert not raw.exists() and not (p/f"{api}_0.png").exists()
    r=subprocess.run([str(engine/"build/Release/project_horizon_manifest_capture.exe"),str(root),str(root/"scenes/v57_packed_normal/scene.txt"),str(raw),api,"prepared","720p","physicalfast","wide4x",str(old/"camera.txt")],env=env,cwd=engine,capture_output=True,text=True,timeout=360)
    (p/(api+".log")).write_text(r.stdout+r.stderr);print(r.stdout[-2000:],r.stderr[-1000:],flush=True)
    assert r.returncode==0 and raw.stat().st_size==3*1280*720*4
    with raw.open("rb") as f:
        for i in range(3):Image.frombytes("RGBA",(1280,720),f.read(1280*720*4)).convert("RGB").save(p/f"{api}_{i}.png")
    raw.unlink()
    rows={};sheet=Image.new("RGB",(1536,3*312),(24,29,36));d=ImageDraw.Draw(sheet)
    for i in range(3):
        off=Image.open(old/f"{api}_off_{i}.png");before=Image.open(prior/f"{api}_{i}.png");after=Image.open(p/f"{api}_{i}.png")
        diff=np.asarray(after,dtype=np.int16)-np.asarray(before,dtype=np.int16)
        rows[str(i)]={"changed":int(np.any(diff!=0,axis=2).sum()),"mae":float(abs(diff).mean()),"max":int(abs(diff).max()),"brighter_pixels":int(np.any(diff>0,axis=2).sum())}
        for j,img in enumerate((off,before,after)):
            sheet.paste(img.resize((512,288)),(512*j,312*i));d.text((512*j+5,312*i+291),f"{api} view {i} "+["GI off","original GI","half point-light bounce"][j],fill="white")
    sheet.save(p/(api+"_compare.png"));(p/(api+"_metrics.json")).write_text(json.dumps(rows,indent=2));print(api,rows,flush=True)
    assert rows["0"]["changed"]==0 and rows["1"]["changed"]>0 and rows["2"]["changed"]>0
