"""Attribute existing contact-review candidates using matched GI-zero controls.

Demodulated luminance differences are attribution, not proof of occlusion.
For an alternate capture, require identical HDR and shadow visibility at
all three selected pixels before transferring evidence.
"""
import argparse,json
from pathlib import Path
import numpy as np
from PIL import Image
from bvg_lighting import LUMA,POLICY
from verify_bvg_sun_atlas import receiver_positions,inside
from visual_guardian_report import digest


def classify_delta(direct,gi):
    delta=direct+gi
    if not np.isfinite(delta) or delta<=0:raise ValueError("invalid contact contrast")
    return "direct_dominated" if direct>=.8*delta else "gi_dominated" if gi>=.8*delta else "mixed"


def evaluate(base,control,target,mask,resolution):
    base,control,target=map(Path,(base,control,target))
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    def array(p,f,dt,ch):return np.fromfile(p/f,dt).reshape(h,w,ch)
    def matched(a,b,files):
        for f in files:
            if digest(a/f)!=digest(b/f):raise ValueError("unmatched input "+f)
    common=("plane0.raw","plane1.raw","plane2.raw","emission.raw","light_records.raw","shadow_depth.raw","point_depth.raw")
    matched(base,control,common+("visibility.raw","shadow_uniform.raw"))
    matched(base,target,common)
    c=np.fromfile(base/"camera.raw","<f4").reshape(48,4)
    cc=np.fromfile(control/"camera.raw","<f4").reshape(48,4)
    if c[46,0]<=0 or cc[46,0]!=0:raise ValueError("expected GI-on/GI-zero")
    c0=c.copy();c0[46,0]=0
    if not np.array_equal(c0,cc):raise ValueError("control policy mismatch")
    matched(base,target,("camera.raw",))
    hdr=array(base,"plane3.raw","<f4",4);direct=array(control,"plane3.raw","<f4",4)
    thdr=array(target,"plane3.raw","<f4",4)
    if not np.array_equal(hdr[...,3],direct[...,3]):raise ValueError("unmatched HDR depth")
    b=array(base,"plane0.raw","u1",4).astype("f4")/255
    n=array(base,"plane1.raw","<f2",4).astype("f4")
    d=array(base,"plane2.raw","<f4",1)[...,0]
    sun=array(base,"visibility.raw","u1",4)[...,0].astype("f4")/255
    tsun=array(target,"visibility.raw","u1",4)[...,0].astype("f4")/255
    e=array(base,"emission.raw","<f2",4).astype("f4")
    if any(not np.isfinite(x).all() for x in (hdr,direct,thdr,n,d,e)):raise ValueError("nonfinite capture")
    m=np.asarray(Image.open(mask).convert("L"))>0
    if m.shape!=(h,w) or not m.any():raise ValueError("empty or mismatched mask")
    u=np.fromfile(base/"shadow_uniform.raw","<f4").astype("f8")
    if len(u)!=64 or u[57]!=1:raise ValueError("expected two-page atlas")
    near=(d<1)&inside(receiver_positions(u[:20].reshape(5,4),d)@u[20:36].reshape(4,4))
    alb=b[...,:3]@LUMA
    valid=(d<1)&(e[...,3]<=1)&(alb>.035)&(b[...,3]<.25)&(n[...,3]>.3)&(e[...,:3].max(2)<1e-5)&(abs(np.linalg.norm(n[...,:3],axis=2)-1)<.01)
    total=hdr[...,:3]@LUMA/np.maximum(alb,.035)
    dl=direct[...,:3]@LUMA/np.maximum(alb,.035)
    gl=total-dl
    log=np.log(np.maximum(total,.002))
    identical=np.all(hdr==thdr,axis=2)&(sun==tsun)
    def comp(a,z):
        return bool(valid[a] and valid[z] and n[a][:3]@n[z][:3]>POLICY["normal_dot"] and abs(n[a][3]-n[z][3])<POLICY["roughness_delta"] and abs(b[a][3]-b[z][3])<POLICY["metal_delta"] and max(abs(b[a][:3]-b[z][:3]))<POLICY["albedo_delta"])
    rows=[];counts={k:0 for k in ("direct_dominated","gi_dominated","mixed","unmatched","far_page")}
    s=max(1,round(3*h/720))
    for y,x in np.argwhere(m):
        y,x=int(y),int(x);p=(y,x)
        if not near[p]:counts["far_page"]+=1;continue
        pairs=[]
        if s<=y<h-s and s<=x<w-s:
            for dy,dx in ((0,s),(s,0),(s,s),(s,-s)):
                for sign in (-1,1):
                    a=(y+sign*dy,x+sign*dx);z=(y-sign*dy,x-sign*dx)
                    if d[a]<d[p]-.0008 and not comp(p,a) and comp(p,z) and n[p][1]>.8 and abs(sun[p]-sun[z])<.035 and log[p]-log[z]>np.log(1.18) and total[p]-total[z]>.02:
                        pairs.append((float(log[p]-log[z]),a,z))
        if not pairs:counts["unmatched"]+=1;continue
        _,a,z=max(pairs)
        if not (identical[p] and identical[a] and identical[z] and near[a] and near[z]):
            counts["unmatched"]+=1;continue
        delta=float(total[p]-total[z]);dd=float(dl[p]-dl[z]);dg=float(gl[p]-gl[z])
        kind=classify_delta(dd,dg)
        counts[kind]+=1
        rows.append({"pixel":[x,y],"occluder_pixel":[a[1],a[0]],"outward_pixel":[z[1],z[0]],"delta_proxy":delta,"direct_delta":dd,"gi_delta":dg,"class":kind})
    return {"scope":__doc__.strip(),"resolution":resolution,"mask_pixels":int(m.sum()),"counts":counts,
            "matched":len(rows),"mask_sha256":digest(mask),"source_sha256":{f:digest(base/f) for f in common+("camera.raw","plane3.raw","visibility.raw")},
            "control_hdr_sha256":digest(control/"plane3.raw"),"target_hdr_sha256":digest(target/"plane3.raw"),"rows":rows}


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("base","control","target","mask","output"):p.add_argument(k)
    p.add_argument("--resolution",choices=("720p","1080p"),required=True)
    a=p.parse_args();r=evaluate(a.base,a.control,a.target,a.mask,a.resolution)
    payload=json.dumps(r,indent=2,allow_nan=False)
    with Path(a.output).open("x",encoding="utf-8") as f:f.write(payload)
    print(json.dumps({k:v for k,v in r.items() if k not in ("rows","source_sha256")},indent=2))
    raise SystemExit(0 if r["matched"] else 1)
