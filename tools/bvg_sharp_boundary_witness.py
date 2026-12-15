"""Replay introduced LFX-003 edge witnesses, retaining exact BVG thresholds."""
import argparse,json
from pathlib import Path
import numpy as np
from PIL import Image
from bvg_lighting import LUMA,POLICY
from bvg_xray import pick
from bvg_chart_delta_audit import FILES
from visual_guardian_report import digest

def witness(proxy,base,normal,depth,sun,valid,x,y):
    h,w=depth.shape;best=None
    for s in sorted({max(1,round(v*h/720)) for v in (1,3)}):
        for dy,dx in ((0,s),(s,0),(s,s),(s,-s)):
            coords=[(y-dy,x-dx),(y,x),(y+dy,x+dx)]
            if any(not (0<=yy<h and 0<=xx<w) for yy,xx in coords):continue
            a,c,b=coords
            def compat(q):
                return valid[c] and valid[q] and normal[c][:3]@normal[q][:3]>POLICY["normal_dot"] and abs(normal[c][3]-normal[q][3])<POLICY["roughness_delta"] and abs(base[c][3]-base[q][3])<POLICY["metal_delta"] and np.max(abs(base[c][:3]-base[q][:3]))<POLICY["albedo_delta"]
            if not compat(a) or not compat(b):continue
            if abs(2*depth[c]-depth[a]-depth[b])>=POLICY["inverse_depth_residual"]*max(.002,1-depth[c]):continue
            if max(abs(sun[c]-sun[a]),abs(sun[c]-sun[b]))>=POLICY["sun_delta"]:continue
            vals=np.array([proxy[q] for q in coords]);lg=np.log(np.maximum(vals,.002));jump=abs(lg[[0,2]]-lg[1])
            score=jump.max()
            if score<=np.log(POLICY["contrast_ratio"]) or jump.min()>=.07 or abs(vals[0]-vals[2])<=.025:continue
            if best is None or score>best[0]:best=(float(score),coords)
    return best

def evaluate(old,new,control,root,manifest,resolution):
    old,new,control=map(Path,(old,new,control));w,h=(1280,720) if resolution=="720p" else (1920,1080)
    for f in FILES:
        if digest(old/"capture"/f)!=digest(new/"capture"/f):raise ValueError("unmatched input "+f)
        if f!="camera.raw" and digest(old/"capture"/f)!=digest(control/f):raise ValueError("control mismatch "+f)
    def read(p,f,dt,ch):return np.fromfile(p/f,dt).reshape(h,w,ch)
    cap=old/"capture"
    c=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
    cc=np.fromfile(control/"camera.raw","<f4").astype("f8").reshape(48,4);c0=c.copy();c0[46,0]=0
    if not np.array_equal(c0,cc):raise ValueError("control camera")
    a=read(cap,"plane3.raw","<f4",4);b=read(new/"capture","plane3.raw","<f4",4);z=read(control,"plane3.raw","<f4",4)
    if not np.array_equal(a[...,3],b[...,3]) or not np.array_equal(a[...,3],z[...,3]):raise ValueError("depth")
    base=read(cap,"plane0.raw","u1",4).astype("f4")/255;n=read(cap,"plane1.raw","<f2",4).astype("f4");d=read(cap,"plane2.raw","<f4",1)[...,0]
    sun=read(cap,"visibility.raw","u1",4)[...,0].astype("f4")/255;em=read(cap,"emission.raw","<f2",4).astype("f4")
    alb=base[...,:3]@LUMA;den=np.maximum(alb,.035)
    valid=(d<1)&(em[...,3]<=1)&(alb>.035)&(base[...,3]<.25)&(n[...,3]>.3)&(em[...,:3].max(-1)<1e-5)&(abs(np.linalg.norm(n[...,:3],axis=-1)-1)<.01)
    ap=a[...,:3]@LUMA/den;bp=b[...,:3]@LUMA/den;dp=z[...,:3]@LUMA/den
    f="BVG-LFX-003.png";am=np.asarray(Image.open(old/"diagnostics"/f).convert("L"))>0;bm=np.asarray(Image.open(new/"diagnostics"/f).convert("L"))>0
    rows=[];cache={};picked={}
    for y,x in zip(*np.where(bm&~am)):
        q=witness(bp,base,n,d,sun,valid,int(x),int(y))
        if q is None:raise ValueError("mask witness mismatch")
        score,coords=q;trip=[]
        for yy,xx in coords:
            if (yy,xx) not in picked:
                ray=c[3,:3]+((xx+.5)*c[4,2]*2-1)*c[1,:3]+((yy+.5)*c[4,3]*2-1)*c[2,:3]
                hit=next((v for v in pick(root,manifest,c[0,:3],ray,float(a[yy,xx,3]),cache) if v["alpha_mode"]=="OPAQUE" and v["depth_error"]<=.002),None)
                picked[yy,xx]={"pixel":[int(xx),int(yy)],"old":float(ap[yy,xx]),"new":float(bp[yy,xx]),"direct":float(dp[yy,xx]),"old_gi":float(ap[yy,xx]-dp[yy,xx]),"new_gi":float(bp[yy,xx]-dp[yy,xx]),"source":hit}
            trip.append(picked[yy,xx])
        rows.append({"pixel":[int(x),int(y)],"score":score,"witness":trip,"prior_raw_witness":witness(ap,base,n,d,sun,valid,int(x),int(y)) is not None})
    return {"scope":__doc__.strip(),"resolution":resolution,"introduced":len(rows),"removed":int((am&~bm).sum()),"rows":rows,"manifest_sha256":digest(manifest),"old_hdr_sha256":digest(cap/"plane3.raw"),"new_hdr_sha256":digest(new/"capture/plane3.raw")}
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("old","new","control","root","manifest"):p.add_argument(k,type=Path)
    p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--output",type=Path,required=True)
    a=p.parse_args();r=evaluate(a.old,a.new,a.control,a.root,a.manifest,a.resolution)
    with a.output.open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    from collections import Counter
    print(a.resolution,"introduced",r["introduced"],"removed",r["removed"],"triangle combinations",Counter(tuple(v["source"]["triangle"] if v["source"] else None for v in q["witness"]) for q in r["rows"]))
