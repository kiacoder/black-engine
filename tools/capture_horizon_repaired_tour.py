"""Capture corrected camera tour and check asset placement against geometric bounds."""
from pathlib import Path
import os,subprocess,json
from PIL import Image,ImageDraw,ImageFont
import numpy as np
from upgrade_horizon_furniture import ROOT,load,read
out=ROOT/"cinematics/v63_station_repaired_tour";out.mkdir(exist_ok=False)
poses=[
("01_main_room","2.2 34.31 -0.2 7.5 33.8 1"),
("02_operations_board","5.45 33.83 -1.9 8.7 33.90 -.05"),
("03_plant_and_storage","5.85 33.85 1.65 8.95 33.45 2.45"),
("04_workstations","5.65 34.1 1.65 7.85 33.75 3.80"),
("05_reverse_room","8.15 34.35 0.6 2.8 33.95 -1.0"),
("06_diagnostic_cart","5.9 33.25 -.25 7.26 33.30 -.38"),
("07_south_workbench","3.0 34.10 -1.7 4.0 33.65 -3.4"),
("08_south_workstation","5.9 34.0 -2.0 7.8 33.8 -3.5"),
("09_north_room","2.3 34.40 8.0 3.1 33.95 11.8"),
("10_sleeping_area","-4.1 34.2 -1.4 -7.9 33.5 .2"),
("11_building_exterior","18 37.5 19 2 34.5 0"),
("12_solar_roof","18 47 15 0 38 0"),
("13_valley_landscape","38 48 37 0 35 0"),
("14_ground_approach","12 34.2 -17 0 34.5 -8"),
("15_storage_lockers","-4.0 34.35 -7.0 -7.5 33.9 -9.0"),
("16_radio_and_plant","6.7 33.9 1.9 8.35 33.75 1.4")]
# Exact point-to-triangle clearance for interior camera origins in local GI geometry.
f=np.fromfile(ROOT/"analysis/gi_quality_v31_operations_repaired/combined.gip",dtype="<u4")
g=f[4:4+int(f[1])]
t=g[int(g[2]):].reshape(-1,12).view("<f4")[:,[0,1,2,4,5,6,8,9,10]].reshape(-1,3,3).astype(float)
def distance(p):
 a,b,c=t[:,0],t[:,1],t[:,2];u=b-a;v=c-a;w=p-a
 n=np.cross(u,v);n2=np.sum(n*n,1)
 h=np.sum(w*n,1);pr=w-n*(h/n2)[:,None]
 uu=np.sum(u*u,1);vv=np.sum(v*v,1);uv=np.sum(u*v,1)
 wu=np.sum(pr*u,1);wv=np.sum(pr*v,1)
 x=(wu*vv-wv*uv)/n2;y=(wv*uu-wu*uv)/n2
 d=np.where((x>=0)&(y>=0)&(x+y<=1),h*h/n2,np.inf)
 for a,b in [(a,b),(b,c),(c,a)]:
  edge=b-a;s=np.clip(np.sum((p-a)*edge,1)/np.sum(edge*edge,1),0,1)
  d=np.minimum(d,np.sum((p-a-s[:,None]*edge)**2,1))
 return float(np.sqrt(d.min()))
checks={}
for name,pose in poses:
 p=np.array([float(x) for x in pose.split()[:3]])
 if name[:2] in ["11","12","13","14"]:continue
 checks[name]=distance(p)
 print(name,"clearance",round(checks[name],3),flush=True)
 assert checks[name]>=.12,(name,checks[name])
for name in ("leaf","leaf_light"):
 j,b=load(ROOT/f"architecture/v63_operations_repaired/{name}.glb")
 pr=j["meshes"][0]["primitives"][0];p=read(j,b,pr["attributes"]["POSITION"])
 print(name,"east wall clearance",9.41-float(p[:,0].max()),flush=True)
 assert p[:,0].max()<9.30
(out/"camera_clearance.json").write_text(json.dumps(checks,indent=2))
cam=out/"camera.txt";cam.write_text(f"HORIZON_CAMERA_V1 {len(poses)*2}\n"+"".join((x+"\n")*2 for _,x in poses))
env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
env.update(BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",BLACK_HORIZON_MANIFEST_GI_WORLD="2",BLACK_HORIZON_MANIFEST_GI_CANDIDATES="3",BLACK_HORIZON_MANIFEST_LOCAL_REFLECTION="1",BLACK_HORIZON_MANIFEST_FILMIC="1",BLACK_HORIZON_MANIFEST_SPATIAL_AA="1",BLACK_ENGINE_HDR_EXPOSURE="0.18")
raw=out/"tour.rgba";p=subprocess.run([str(Path.cwd()/"build/Release/project_horizon_manifest_capture.exe"),str(ROOT),str(ROOT/"scenes/v63_operations_repaired/scene.txt"),str(raw),"vulkan","prepared","1080p","physicalfast","wide4x",str(cam)],env=env,capture_output=True,text=True,timeout=240)
(out/"tour.log").write_text(p.stdout+p.stderr);p.check_returncode();assert raw.stat().st_size==len(poses)*2*1920*1080*4
f=np.memmap(raw,mode="r",dtype=np.uint8,shape=(len(poses)*2,1080,1920,4))
for i,(name,_) in enumerate(poses):Image.fromarray(np.array(f[i*2+1,:,:,:3])).save(out/(name+".png"))
del f;raw.unlink()
for page in range(4):
 sheet=Image.new("RGB",(1920,1144),(18,24,31));d=ImageDraw.Draw(sheet);font=ImageFont.truetype("C:/Windows/Fonts/segoeui.ttf",22)
 for i,(name,_) in enumerate(poses[page*4:(page+1)*4]):
  x=i%2*960;y=i//2*572
  sheet.paste(Image.open(out/(name+".png")).resize((960,540),Image.Resampling.LANCZOS),(x,y+32));d.text((x+12,y+2),name.replace("_"," "),fill="white",font=font)
 sheet.save(out/f"gallery_{page+1}.png")
print("Captured",len(poses),"1080p images",flush=True)
