"""V56 exact dispatch and regional-reference audit for LFX-008 underlit pixels.

Oriented/triangle/chart contributions are evaluated with the same independent
native lookups used by V54. Volume fallback is compared with the separate
regional probe reintegration model; that is diagnostic, not path-traced truth.
No mask is cleared by this audit.
"""
import argparse,json,hashlib,os
from pathlib import Path
import numpy as np
from PIL import Image
from bvg_gi_contact_chart_audit import field_inputs,fnv
from bvg_oriented_gi import integrate_oriented
from bvg_oriented_chart_audit import lookup as oriented_lookup
from bvg_triangle_gi_audit import lookup as triangle_lookup
from verify_bvg_mesh_chart import chart_lookup
from bvg_lighting import LUMA

def sha(p):
 h=hashlib.sha256()
 with Path(p).open("rb") as f:
  for b in iter(lambda:f.read(1024*1024),b""):h.update(b)
 return h.hexdigest()

def main():
 p=argparse.ArgumentParser()
 p.add_argument("--report",type=Path,required=True);p.add_argument("--control",type=Path,required=True)
 p.add_argument("--field",type=Path,required=True);p.add_argument("--charts",type=Path,required=True)
 p.add_argument("--oriented",type=Path,required=True);p.add_argument("--triangle",type=Path,required=True)
 p.add_argument("--output",type=Path,required=True);a=p.parse_args()
 root=Path(__file__).resolve().parents[1];os.chdir(root)
 report=json.loads(a.report.read_text(encoding="utf-8"))
 if report["resolution"]!="1080p":raise ValueError("LFX008 audit requires 1080p")
 check=next(q for q in report["checks"] if q["id"]=="BVG-LFX-008")
 if check["status"]!="FAIL":raise ValueError("LFX008 is not an active failure")
 mask_name=check["diagnostic_mask"]
 if Path(mask_name).name!=mask_name:raise ValueError("unsafe mask path")
 mask_path=a.report.parent/mask_name
 if sha(mask_path)!=report["evidence_sha256"]["diagnostic_masks"][mask_name]:raise ValueError("LFX008 mask hash mismatch")
 mask=np.asarray(Image.open(mask_path).convert("L"))>0
 h,w=1080,1920
 if mask.shape!=(h,w) or int(mask.sum())!=int(check["affected_pixels"]):raise ValueError("LFX008 mask count mismatch")
 cap=Path(report["capture"]);ctl=a.control
 if not cap.is_absolute():cap=root/cap
 if not ctl.is_absolute():ctl=root/ctl
 def read(path,name,dtype,channels):return np.fromfile(path/name,dtype).reshape(h,w,channels)
 cam=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
 cam0=np.fromfile(ctl/"camera.raw","<f4").astype("f8").reshape(48,4)
 camcheck=cam.copy();camcheck[46,0]=0
 if cam[46,0]!=1 or cam[46,3]!=3 or not np.array_equal(camcheck,cam0):raise ValueError("GI camera policy mismatch")
 for name,dtype,ch in (("plane0.raw","u1",4),("plane1.raw","<f2",4),("plane2.raw","<f4",1),("visibility.raw","u1",4),("emission.raw","<f2",4)):
  if not np.array_equal(read(cap,name,dtype,ch),read(ctl,name,dtype,ch)):raise ValueError("matched control mismatch: "+name)
 for name in ("light_records.raw","shadow_depth.raw","point_depth.raw","shadow_uniform.raw"):
  if sha(cap/name)!=sha(ctl/name):raise ValueError("matched control mismatch: "+name)
 hdr=read(cap,"plane3.raw","<f4",4).astype("f8")
 direct=read(ctl,"plane3.raw","<f4",4).astype("f8")
 if not np.array_equal(hdr[:,:,3],direct[:,:,3]):raise ValueError("HDR depth mismatch")
 depth=read(cap,"plane2.raw","<f4",1)[:,:,0].astype("f8")
 sn=read(cap,"plane1.raw","<f2",4)[...,:3].astype("f8")
 sn/=np.maximum(np.linalg.norm(sn,axis=-1,keepdims=True),1e-30)
 mat=read(cap,"plane0.raw","u1",4).astype("f8")/255
 emission=read(cap,"emission.raw","<f2",4).astype("f8")
 if np.any(emission[:,:,3][mask]>1):raise ValueError("leaf term contaminates underlit mask")
 points=[];geoms=[];shades=[];rows=[];valid_pixels=[]
 for y,x in zip(*np.nonzero(mask)):
  if depth[y,x]>=1:raise ValueError("underlit pixel has no receiver depth")
  d=float(depth[y,x]);zc=d if d<1 else .999999
  distance=float(cam[4,1]/(zc-cam[4,0]))
  ray=cam[3,:3]+((x+.5)*cam[4,2]*2-1)*cam[1,:3]+((y+.5)*cam[4,3]*2-1)*cam[2,:3]
  world=cam[0,:3]+ray*float(hdr[y,x,3])
  zx=float(depth[y,min(x^1,w-1)]);zy=float(depth[min(y^1,h-1),x])
  zx=zx if zx<1 else .999999;zy=zy if zy<1 else .999999
  sx=1. if x%2==0 else -1.;sy=1. if y%2==0 else -1.
  ddx=-distance*(zx-zc)/(zx-cam[4,0])*sx;ddy=-distance*(zy-zc)/(zy-cam[4,0])*sy
  step_x=2*cam[4,2]*cam[1,:3];step_y=2*cam[4,3]*cam[2,:3]
  dx=ray*ddx+step_x*(distance+sx*ddx);dy=ray*ddy+step_y*(distance+sy*ddy)
  dz=max(abs(ddx),abs(ddy));threshold=max(.04,distance*.025)
  if cam[47,0]>2.5 and dz>threshold:
   px=x-int(sx);py=y-int(sy)
   if 0<=px<w and depth[y,px]<1:
    qd=float(depth[y,px]);v=distance*(qd-zc)/(qd-cam[4,0])*sx
    if abs(v)<abs(ddx):ddx=v;dx=ray*v+step_x*(distance-sx*v)
   if 0<=py<h and depth[py,x]<1:
    qd=float(depth[py,x]);v=distance*(qd-zc)/(qd-cam[4,0])*sy
    if abs(v)<abs(ddy):ddy=v;dy=ray*v+step_y*(distance-sy*v)
   dz=max(abs(ddx),abs(ddy))
  gn=np.cross(dx,dy);g2=float(gn@gn)
  if dz>threshold or g2<1e-14:gn=sn[y,x].copy()
  else:gn/=np.sqrt(g2)
  if gn@sn[y,x]<0:gn=-gn
  if world[0]>cam[46,1]:raise ValueError("outdoor sky receiver in LFX008")
  points.append(world);geoms.append(gn);shades.append(sn[y,x]);valid_pixels.append((int(x),int(y)))
  alb=max(float(mat[y,x,:3]@LUMA),.035)
  gi=hdr[y,x,:3]-direct[y,x,:3]
  rows.append({"pixel":[int(x),int(y)],"world":world.tolist(),"normal":sn[y,x].tolist(),"geometric_normal":gn.tolist(),
   "native_gi_rgb":gi.tolist(),"native_gi_normalized":float(gi@LUMA/alb),
   "full_proxy":float(hdr[y,x,:3]@LUMA/alb),"direct_proxy":float(direct[y,x,:3]@LUMA/alb),
   "albedo_luma":alb,"material_rgb":mat[y,x,:3].tolist(),"metal":float(mat[y,x,3])})
 points=np.asarray(points);geoms=np.asarray(geoms);shades=np.asarray(shades)
 oriented=np.fromfile(a.oriented,"<u4");triangle=np.fromfile(a.triangle,"<u4");charts=np.fromfile(a.charts,"<u4")
 rm,re=oriented_lookup(oriented,points,geoms,shades)
 tm,te=triangle_lookup(triangle,points,geoms,shades,rm>=0)
 cm,ce=chart_lookup(a.charts,points,shades)
 path=np.where(rm>=0,"oriented",np.where(tm>=0,"triangle",np.where(cm>=0,"chart","volume")))
 field,params=field_inputs(a.field)
 if list(oriented[4:8])!=fnv(field)+fnv(charts):raise ValueError("oriented field fingerprint mismatch")
 if list(triangle[4:8])!=fnv(oriented)+fnv(charts):raise ValueError("triangle field fingerprint mismatch")
 regional128=integrate_oriented(points,geoms,shades,128,.35,*params)
 regional256=integrate_oriented(points,geoms,shades,256,.35,*params)
 for i,row in enumerate(rows):
  x,y=row["pixel"];alb=row["albedo_luma"];factor=mat[y,x,:3]*(1-mat[y,x,3])/np.pi
  if path[i]=="oriented":energy=re[i]
  elif path[i]=="triangle":energy=te[i]
  elif path[i]=="chart":energy=ce[i]
  else:energy=regional256[i]
  pred=energy*factor
  target=np.asarray(row["native_gi_rgb"])
  row.update({"dispatch_path":str(path[i]),"oriented_index":int(rm[i]),"triangle_index":int(tm[i]),"chart_index":int(cm[i]),
   "predicted_gi_rgb":pred.tolist(),"predicted_gi_normalized":float(pred@LUMA/alb),
   "scaled_rgb_error":float(np.max(np.abs(target-pred)/np.maximum(.1,np.maximum(target,pred)))),
   "regional_128_normalized":float((regional128[i]*factor)@LUMA/alb),
   "regional_256_normalized":float((regional256[i]*factor)@LUMA/alb),
   "regional_sampling_delta":float(np.max(np.abs(regional256[i]-regional128[i])))})
 counts={k:int(np.sum(path==k)) for k in ("oriented","triangle","chart","volume")}
 report_out={"scope":"Exact oriented/triangle/chart dispatch replay; separate regional probe reintegration is compared as an additional model on every receiver, not ground-truth path tracing. This audit does not clear LFX-008.",
  "resolution":"1080p","mask_pixels":int(mask.sum()),"replayed_pixels":len(rows),"path_counts":counts,
  "native_gi_normalized_min":min(r["native_gi_normalized"] for r in rows),
  "native_gi_normalized_max":max(r["native_gi_normalized"] for r in rows),
  "native_gi_normalized_median":float(np.median([r["native_gi_normalized"] for r in rows])),
  "full_proxy_max":max(r["full_proxy"] for r in rows),"direct_proxy_max":max(r["direct_proxy"] for r in rows),
  "nonvolume_max_scaled_error":max((r["scaled_rgb_error"] for r in rows if r["dispatch_path"]!="volume"),default=None),
  "regional_model_max_abs_luma_error":max(abs(r["native_gi_normalized"]-r["regional_256_normalized"]) for r in rows),
  "regional_model_median_normalized":float(np.median([r["regional_256_normalized"] for r in rows])),
  "regional_sampling_delta_max":max(r["regional_sampling_delta"] for r in rows),
  "mask_sha256":sha(mask_path),"candidate_hdr_sha256":sha(cap/"plane3.raw"),"control_hdr_sha256":sha(ctl/"plane3.raw"),
  "field_sha256":sha(a.field),"charts_sha256":sha(a.charts),"oriented_sha256":sha(a.oriented),"triangle_sha256":sha(a.triangle),"rows":rows}
 a.output.write_text(json.dumps(report_out,indent=2,allow_nan=False),encoding="utf-8")
 print(json.dumps({k:v for k,v in report_out.items() if k!="rows"},indent=2),flush=True)
 return 0
if __name__=="__main__":raise SystemExit(main())
