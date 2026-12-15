"""V56 matched-control channel audit for the LFX-004 chromatic discontinuity.

Replays the detector's local pair eligibility and chroma score at every flagged
pixel, then compares the same pair in the GI-zero direct-light control and in
the nonnegative GI residual. Chroma is non-additive: classifications are
diagnostic comparisons, not causal proof or a quality-gate override.
"""
import argparse,json,hashlib,math,os
from pathlib import Path
import numpy as np
from PIL import Image

LUMA=np.array([.2126,.7152,.0722],dtype="f8")
def sha(p):
 h=hashlib.sha256()
 with Path(p).open("rb") as f:
  for b in iter(lambda:f.read(1024*1024),b""):h.update(b)
 return h.hexdigest()
def chroma(rgb,base):
 q=np.log(np.maximum(rgb,.0005)/np.maximum(base,.035))
 return q-q.mean(axis=2,keepdims=True)
def pair_delta(c,a,b,y,x):
 ca=float(np.max(np.abs(c[y,x]-c[a[0],a[1]])))
 cb=float(np.max(np.abs(c[y,x]-c[b[0],b[1]])))
 hi=a if ca>=cb else b
 v=(c[y,x]-c[hi[0],hi[1]]).tolist()
 return ca,cb,v

def main():
 p=argparse.ArgumentParser()
 p.add_argument("--report",type=Path,required=True);p.add_argument("--control",type=Path,required=True)
 p.add_argument("--output",type=Path,required=True)
 a=p.parse_args()
 root=Path(__file__).resolve().parents[1];os.chdir(root)
 report=json.loads(a.report.read_text(encoding="utf-8"))
 if report["resolution"]!="1080p":raise ValueError("V56 LFX004 audit expects 1080p")
 check=next(q for q in report["checks"] if q["id"]=="BVG-LFX-004")
 if check["status"]!="FAIL":raise ValueError("LFX-004 is not an active failure in this report")
 cap=Path(report["capture"]);ctl=a.control
 if not cap.is_absolute():cap=root/cap
 if not ctl.is_absolute():ctl=root/ctl
 w,h=1920,1080
 mask_name=check["diagnostic_mask"]
 if Path(mask_name).name!=mask_name:raise ValueError("unsafe diagnostic mask path")
 mask_path=a.report.parent/mask_name
 expected=report["evidence_sha256"]["diagnostic_masks"][mask_name]
 if sha(mask_path)!=expected:raise ValueError("LFX004 mask hash mismatch")
 mask=np.asarray(Image.open(mask_path).convert("L"))>0
 if mask.shape!=(h,w) or int(mask.sum())!=int(check["affected_pixels"]):raise ValueError("LFX004 mask count/shape mismatch")
 def read(path,name,dtype,channels):
  return np.fromfile(path/name,dtype).reshape(h,w,channels)
 camera=np.fromfile(cap/"camera.raw","<f4").reshape(48,4)
 camera0=np.fromfile(ctl/"camera.raw","<f4").reshape(48,4)
 c0=camera.copy();c0[46,0]=0
 if camera[46,0]!=1 or camera[46,3]!=3 or not np.array_equal(c0,camera0):raise ValueError("GI-on/off camera policy mismatch")
 for name,dtype,ch in (("plane0.raw","u1",4),("plane1.raw","<f2",4),("plane2.raw","<f4",1),("visibility.raw","u1",4),("emission.raw","<f2",4)):
  if not np.array_equal(read(cap,name,dtype,ch),read(ctl,name,dtype,ch)):raise ValueError("GI-zero control input mismatch: "+name)
 for name in ("light_records.raw","shadow_depth.raw","point_depth.raw","shadow_uniform.raw"):
  if sha(cap/name)!=sha(ctl/name):raise ValueError("GI-zero control input mismatch: "+name)
 hdr=read(cap,"plane3.raw","<f4",4).astype("f8")
 direct=read(ctl,"plane3.raw","<f4",4).astype("f8")
 if not np.array_equal(hdr[:,:,3],direct[:,:,3]):raise ValueError("HDR depth mismatch")
 base=read(cap,"plane0.raw","u1",4).astype("f8")/255
 normal=read(cap,"plane1.raw","<f2",4).astype("f8")
 depth=read(cap,"plane2.raw","<f4",1)[:,:,0].astype("f8")
 sun=read(cap,"visibility.raw","u1",4)[:,:,0].astype("f8")/255
 emission=read(cap,"emission.raw","<f2",4).astype("f8")
 leaf=emission[:,:,3]>1
 alb=base[:,:,:3]@LUMA
 valid=(depth<1)&~leaf&(alb>.035)&(base[:,:,3]<.25)&(normal[:,:,3]>.3)&(emission[:,:,:3].max(2)<1e-5)
 valid&=np.abs(np.linalg.norm(normal[:,:,:3],axis=2)-1)<.01
 lum=np.maximum(hdr[:,:,:3]@LUMA,0)
 lum0=np.maximum(direct[:,:,:3]@LUMA,0)
 chroma_full=chroma(hdr[:,:,:3],base[:,:,:3])
 chroma_direct=chroma(direct[:,:,:3],base[:,:,:3])
 gi=np.maximum(hdr[:,:,:3]-direct[:,:,:3],0)
 chroma_gi=chroma(gi,base[:,:,:3])
 scales=sorted({max(1,round(v*h/720)) for v in (1,3,7,15)})
 max_scale=max(1,round(3*h/720))
 yy,xx=np.nonzero(mask);rows=[]
 for y,x in zip(yy.tolist(),xx.tolist()):
  best=None
  for s in scales:
   if s>max_scale:continue
   for dy,dx in ((0,s),(s,0),(s,s),(s,-s)):
    ay,ax=y-dy,x-dx;by,bx=y+dy,x+dx
    if min(ay,ax,by,bx)<0 or ay>=h or by>=h or ax>=w or bx>=w:continue
    if not (valid[y,x] and valid[ay,ax] and valid[by,bx]):continue
    dot_a=float(normal[y,x,:3]@normal[ay,ax,:3]);dot_b=float(normal[y,x,:3]@normal[by,bx,:3])
    if min(dot_a,dot_b)<=.965:continue
    if max(abs(float(normal[y,x,3]-normal[ay,ax,3])),abs(float(normal[y,x,3]-normal[by,bx,3])))>=.08:continue
    if max(abs(float(base[y,x,3]-base[ay,ax,3])),abs(float(base[y,x,3]-base[by,bx,3])))>=.05:continue
    if max(float(np.max(abs(base[y,x,:3]-base[ay,ax,:3]))),float(np.max(abs(base[y,x,:3]-base[by,bx,:3]))))>=.11:continue
    if abs(2*depth[y,x]-depth[ay,ax]-depth[by,bx])>=.0015*max(.002,1-depth[y,x]):continue
    if max(abs(float(sun[y,x]-sun[ay,ax])),abs(float(sun[y,x]-sun[by,bx])))>=.035:continue
    if min(float(base[y,x,:3].min()),1)<=.07 or min(lum[y,x],lum[ay,ax],lum[by,bx])<=.008:continue
    ca,cb,vec=pair_delta(chroma_full,(ay,ax),(by,bx),y,x)
    score=max(ca,cb)
    if min(ca,cb)>=.08 or score<=.28:continue
    da,db,dvec=pair_delta(chroma_direct,(ay,ax),(by,bx),y,x)
    ga,gb,gvec=pair_delta(chroma_gi,(ay,ax),(by,bx),y,x)
    dscore=max(da,db);gscore=max(ga,gb)
    dcondition=min(da,db)<.08 and dscore>.28
    gcondition=min(ga,gb)<.08 and gscore>.28
    candidate={"pixel":[x,y],"scale":s,"offset":[dx,dy],"neighbors":[[ax,ay],[bx,by]],
      "full_chroma_delta":[ca,cb],"full_score":score,"full_high_side_delta_rgb_log":vec,
      "direct_chroma_delta":[da,db],"direct_score":dscore,"direct_high_side_delta_rgb_log":dvec,
      "gi_residual_chroma_delta":[ga,gb],"gi_residual_score":gscore,"gi_high_side_delta_rgb_log":gvec,
      "luma_full":[float(lum[y,x]),float(lum[ay,ax]),float(lum[by,bx])],
      "luma_direct":[float(lum0[y,x]),float(lum0[ay,ax]),float(lum0[by,bx])],
      "gi_rgb":[float(v) for v in gi[y,x]],"direct_reproduces_chroma":bool(dcondition),"gi_residual_reproduces_chroma":bool(gcondition)}
    if best is None or score>best["full_score"]:best=candidate
  if best is None:
   rows.append({"pixel":[x,y],"reproduced":False});continue
  rows.append({"reproduced":True,**best})
 reproduced=[r for r in rows if r.get("reproduced")]
 direct_n=sum(r["direct_reproduces_chroma"] for r in reproduced)
 gi_n=sum(r["gi_residual_reproduces_chroma"] for r in reproduced)
 both=sum(r["direct_reproduces_chroma"] and r["gi_residual_reproduces_chroma"] for r in reproduced)
 summary={"scope":"Matched-control chroma comparison only. Chroma is non-additive; this does not establish physical cause or clear LFX-004.",
  "resolution":"1080p","mask_pixels":int(mask.sum()),"reproduced_detector_pixels":len(reproduced),"not_reproduced":len(rows)-len(reproduced),
  "direct_control_reproduces":int(direct_n),"gi_residual_reproduces":int(gi_n),"both_reproduce":int(both),
  "direct_only":int(direct_n-both),"gi_only":int(gi_n-both),"neither":int(len(reproduced)-direct_n-gi_n+both),
  "max_full_score":max((r["full_score"] for r in reproduced),default=None),
  "mask_sha256":sha(mask_path),"candidate_hdr_sha256":sha(cap/"plane3.raw"),"control_hdr_sha256":sha(ctl/"plane3.raw"),
  "report_sha256":sha(a.report),"rows":rows}
 a.output.write_text(json.dumps(summary,indent=2,allow_nan=False),encoding="utf-8")
 print(json.dumps({k:v for k,v in summary.items() if k!="rows"},indent=2),flush=True)
 return 0 if len(reproduced)==len(rows) else 2
if __name__=="__main__":raise SystemExit(main())
