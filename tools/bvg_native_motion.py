"""Native world-space camera reprojection with conservative matched-surface masks.
Heuristic stability detector on rough, nonmetallic regions, not a TAA oracle.
"""
import numpy as np

def reprojection(previous,current,pc,cc):
    h,w=current["hdr"].shape[:2]
    for c in (pc,cc):
        if c.shape!=(48,4) or not np.isfinite(c).all() or not np.allclose(c[4,2:],[1/w,1/h],rtol=1e-5):
            raise ValueError("invalid motion camera")
    if not np.array_equal(pc[5:],cc[5:]):raise ValueError("motion lighting policy differs")
    for f in (previous,current):
        if any(not np.isfinite(a).all() for a in f.values()):raise ValueError("nonfinite motion frame")
    y,x=np.ogrid[:h,:w];z=current["hdr"][:,:,3].astype("f8")
    ray=cc[3,:3]+((x+.5)*cc[4,2]*2-1)[...,None]*cc[1,:3]+((y+.5)*cc[4,3]*2-1)[...,None]*cc[2,:3]
    world=cc[0,:3]+ray*z[...,None]
    delta=world-pc[0,:3];pz=delta@pc[3,:3];safe=np.where(pz>1e-6,pz,1)
    u=((delta@pc[1,:3])/(pc[1,:3]@pc[1,:3])/safe*.5+.5)*w
    v=((delta@pc[2,:3])/(pc[2,:3]@pc[2,:3])/safe*.5+.5)*h
    inside=(u>=1)&(u<w-1)&(v>=1)&(v<h-1)&(pz>0)&(z>0)
    px=np.clip(np.floor(u).astype(int),0,w-1);py=np.clip(np.floor(v).astype(int),0,h-1)
    old=previous["hdr"][py,px];new=current["hdr"];pn=previous["normal"][py,px];cn=current["normal"]
    pa=previous["material"][py,px].astype("f4");ca=current["material"].astype("f4")
    depth=abs(old[:,:,3]-pz)<np.maximum(.025,pz*.01)
    normal=np.sum(pn[:,:,:3]*cn[:,:,:3],axis=2)>.98
    material=np.max(abs(pa-ca),axis=2)<=5
    rough=(pn[:,:,3]>.65)&(cn[:,:,3]>.65)&(pa[:,:,3]<26)&(ca[:,:,3]<26)
    # Reject large source neighborhood gradients (occlusion/shadow boundaries).
    def smooth(a):
        l=a[:,:,:3].astype("f4")
        d=np.zeros((h,w),np.float32)
        dx=np.max(abs(l[:,1:]-l[:,:-1])/np.maximum(.1,np.maximum(l[:,1:],l[:,:-1])),axis=2)
        dy=np.max(abs(l[1:]-l[:-1])/np.maximum(.1,np.maximum(l[1:],l[:-1])),axis=2)
        d[:,1:]=np.maximum(d[:,1:],dx);d[:,:-1]=np.maximum(d[:,:-1],dx)
        d[1:]=np.maximum(d[1:],dy);d[:-1]=np.maximum(d[:-1],dy)
        return d<.08
    valid=inside&depth&normal&material&rough&smooth(previous["hdr"])[py,px]
    if not valid.any():raise ValueError("no valid rough-surface reprojection samples")
    err=np.max(abs(old[:,:,:3]-new[:,:,:3])/np.maximum(.1,np.maximum(old[:,:,:3],new[:,:,:3])),axis=2)
    bad=valid&(err>.20)
    return {"matched_fraction":float(valid.mean()),"bad_fraction":float(bad.sum()/valid.sum()),"p95":float(np.percentile(err[valid],95)),"matched_pixels":int(valid.sum())},bad

def motion_group(g):
    root=g.root/"motion";frames=range(64,72)
    suffixes=("camera","display","hdr","visibility","normal","material")
    expected={f"{i}_{suffix}.raw" for i in frames for suffix in suffixes}
    if not root.is_dir() or {p.name for p in root.glob("*.raw")}!=expected:raise ValueError("expected exact eight-frame motion capture")
    def load(i):
        c=np.fromfile(root/f"{i}_camera.raw","<f4").astype("f8").reshape(-1,4)
        a={k:g.array(f"motion/{i}_{k}.raw",dt,4).astype("f4") for k,dt in (("hdr","<f4"),("normal","<f2"),("material","u1"))}
        return a,c
    prev,pc=load(64);rows=[];mask=np.zeros((g.h,g.w),bool)
    motion=0.
    for i in range(65,72):
        cur,cc=load(i);motion+=np.linalg.norm(pc[0,:3]-cc[0,:3])
        m,b=reprojection(prev,cur,pc,cc);m["frame"]=i;rows.append(m);mask|=b;prev,pc=cur,cc
    g.metric("BVG-MOT-001","camera motion path length",motion,low=.01,kind="temporal")
    g.metric("BVG-MOT-002","minimum rough-surface reprojection coverage",min(m["matched_fraction"] for m in rows),low=.10,kind="temporal")
    g.metric("BVG-MOT-003","maximum reprojected radiance instability fraction",max(m["bad_fraction"] for m in rows),high=.05,mask=mask,kind="temporal")
    g.results[-1]["detail"]=rows
