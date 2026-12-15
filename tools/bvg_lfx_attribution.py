"""V35 exact-threshold witness attribution on matched native GI-zero controls.

For each existing accepted LFX mask, replay the strongest eligible triplet.
Luma contrast decomposes additively into GI and direct contributions.
Chroma is non-additive; report its witness separately without assigning causality.
No mask suppression or quality pass is inferred from attribution.
"""
import argparse,json
from pathlib import Path
import numpy as np
from PIL import Image
from bvg_lighting import LUMA,POLICY
from bvg_chart_delta_audit import FILES
from visual_guardian_report import digest

def classify(direct,gi):
    total=direct+gi
    if np.any(~np.isfinite(total)) or np.any(total<=0):raise ValueError("nonpositive contrast")
    return np.where(direct>=.8*total,0,np.where(gi>=.8*total,1,2))
def evaluate(cap,zero,report):
    cap,zero,report=map(Path,(cap,zero,report))
    rr=json.loads((report/"report.json").read_text())
    w,h=(1920,1080) if rr["resolution"]=="1080p" else (1280,720)
    run,zrun=[json.loads((x.parent/"run.json").read_text()) for x in (cap,zero)]
    if run["input_sha256"]!=zrun["input_sha256"] or zrun["status"]!="CONTROL_CAPTURED":raise ValueError("control provenance")
    for f in ("camera.raw","plane0.raw","plane1.raw","plane2.raw","plane3.raw","visibility.raw","emission.raw"):
        if rr["evidence_sha256"]["buffers"].get(f)!=digest(cap/f):raise ValueError("report input mismatch "+f)
    for f in (*FILES,"cluster_words.raw"):
        if f!="camera.raw" and digest(cap/f)!=digest(zero/f):raise ValueError("unmatched "+f)
    c=np.fromfile(cap/"camera.raw","<f4").reshape(48,4)
    z=np.fromfile(zero/"camera.raw","<f4").reshape(48,4);c0=c.copy();c0[46,0]=0
    if c[46,0]<=0 or not np.array_equal(c0,z):raise ValueError("control policy")
    def read(p,f,dt,ch):return np.fromfile(p/f,dt).reshape(h,w,ch)
    a=read(cap,"plane3.raw","<f4",4);b=read(zero,"plane3.raw","<f4",4)
    if not np.array_equal(a[:,:,3],b[:,:,3]):raise ValueError("depth mismatch")
    mat=read(cap,"plane0.raw","u1",4).astype("f4")/255
    n=read(cap,"plane1.raw","<f2",4).astype("f4");d=read(cap,"plane2.raw","<f4",1)[:,:,0]
    sun=read(cap,"visibility.raw","u1",4)[:,:,0].astype("f4")/255
    em=read(cap,"emission.raw","<f2",4).astype("f4")
    if any(not np.isfinite(x).all() for x in (a,b,mat,n,d,em)):raise ValueError("nonfinite")
    alb=mat[:,:,:3]@LUMA;den=np.maximum(alb,.035)
    valid=(d<1)&(em[:,:,3]<=1)&(alb>.035)&(mat[:,:,3]<.25)&(n[:,:,3]>.3)&(em[:,:,:3].max(2)<1e-5)&(abs(np.linalg.norm(n[:,:,:3],axis=2)-1)<.01)
    total=a[:,:,:3]@LUMA/den;direct=b[:,:,:3]@LUMA/den;gi=total-direct;lg=np.log(np.maximum(total,.002))
    chroma=np.log(np.maximum(a[:,:,:3],.0005)/np.maximum(mat[:,:,:3],.035));chroma-=chroma.mean(2,keepdims=True)
    lum=a[:,:,:3]@LUMA
    negative=np.max((b[:,:,:3]-a[:,:,:3])/np.maximum(.1,np.maximum(a[:,:,:3],b[:,:,:3])),axis=2)
    result={};scales=sorted({max(1,round(v*h/720)) for v in (1,3,7,15)})
    for check in rr["checks"]:
        code=check["id"]
        if not code.startswith("BVG-LFX-") or check["status"]!="FAIL" or code[-3:] not in ("001","002","003","004","006","007","008"):continue
        f=report/check["diagnostic_mask"]
        if digest(f)!=rr["evidence_sha256"]["diagnostic_masks"][f.name]:raise ValueError("mask hash")
        mask=np.asarray(Image.open(f).convert("L"))>0
        if mask.shape!=(h,w) or int(mask.sum())!=check["affected_pixels"]:raise ValueError("mask coverage")
        ys,xs=np.where(mask);p=(ys,xs);best=np.zeros(len(xs));other=np.full((len(xs),2),-1,dtype=int);direction=np.zeros(len(xs))
        def compatible(a,b):
            return valid[a]&valid[b]&(np.sum(n[a][:,:3]*n[b][:,:3],axis=1)>POLICY["normal_dot"])&(abs(n[a][:,3]-n[b][:,3])<POLICY["roughness_delta"])&(abs(mat[a][:,3]-mat[b][:,3])<POLICY["metal_delta"])&(np.max(abs(mat[a][:,:3]-mat[b][:,:3]),axis=1)<POLICY["albedo_delta"])
        for s in scales:
            for dy,dx in ((0,s),(s,0),(s,s),(s,-s)):
                inside=(ys>=abs(dy))&(ys<h-abs(dy))&(xs>=abs(dx))&(xs<w-abs(dx))
                i=np.flatnonzero(inside);c=(ys[i],xs[i]);l=(c[0]-dy,c[1]-dx);r=(c[0]+dy,c[1]+dx)
                if not len(i):continue
                same=compatible(c,l)&compatible(c,r)&(abs(2*d[c]-d[l]-d[r])<POLICY["inverse_depth_residual"]*np.maximum(.002,1-d[c]))
                eligible=same&(np.maximum(abs(sun[c]-sun[l]),abs(sun[c]-sun[r]))<POLICY["sun_delta"])
                lc,ll,lr=lg[c],lg[l],lg[r]
                bright=np.minimum(lc-ll,lc-lr);dark=np.minimum(ll-lc,lr-lc)
                ba=total[c]-np.maximum(total[l],total[r]);da=np.minimum(total[l],total[r])-total[c]
                bright_side=ll>=lr;dark_side=ll<=lr
                if code.endswith("001"):score=bright;ok=eligible&(bright>np.log(POLICY["ridge_ratio"]))&(ba>.018);left=bright_side
                elif code.endswith("002"):score=dark;ok=eligible&(dark>np.log(POLICY["ridge_ratio"]))&(da>.018);left=dark_side
                elif code.endswith("003"):
                    if s>max(1,round(3*h/720)):continue
                    dl,dr=abs(lc-ll),abs(lc-lr);score=np.maximum(dl,dr);left=dl>=dr
                    ok=eligible&(score>np.log(POLICY["contrast_ratio"]))&(np.minimum(dl,dr)<.07)&(abs(total[l]-total[r])>.025)
                elif code.endswith("004"):
                    if s>max(1,round(3*h/720)):continue
                    ca=np.max(abs(chroma[c]-chroma[l]),1);cb=np.max(abs(chroma[c]-chroma[r]),1);score=np.maximum(ca,cb);left=ca>=cb
                    neutral=(mat[c][:,:3].min(1)>.07)&(lum[c]>.008)&(lum[l]>.008)&(lum[r]>.008)
                    ok=eligible&neutral&(np.minimum(ca,cb)<.08)&(score>POLICY["chroma_log_delta"])
                elif code.endswith("006"):
                    if s!=max(1,round(3*h/720)):continue
                    for near,far in ((l,r),(r,l)):
                        score=lg[c]-lg[far]
                        ok=compatible(c,far)&(d[near]<d[c]-.0008)&(~compatible(c,near))&(n[c][:,1]>.8)&(abs(sun[c]-sun[far])<.035)&(score>np.log(1.18))&(total[c]-total[far]>.02)
                        sel=ok&(score>best[i]);j=i[sel];best[j]=score[sel];other[j]=np.stack(far,axis=1)[sel]
                    continue
                elif code.endswith("007"):
                    if s!=scales[0]:continue
                    score=np.maximum(bright,dark);left=np.where(bright>=dark,bright_side,dark_side)
                    ok=eligible&(score>np.log(2.5))&(np.maximum(ba,da)>.04)
                elif code.endswith("008"):
                    if s<max(2,round(7*h/720)):continue
                    score=dark;left=dark_side;ok=eligible&(total[c]<.04)&(np.minimum(total[l],total[r])>.12)
                else:raise ValueError("code")
                sel=ok&(score>best[i]);j=i[sel];best[j]=score[sel]
                other[j]=np.stack((np.where(left,l[0],r[0]),np.where(left,l[1],r[1])),1)[sel]
        if np.any(best<=0) or np.any(other<0):raise ValueError(f"{code}: unreplayed witnesses {int((best<=0).sum())}")
        q=tuple(other.T)
        if code.endswith("004"):result[code]={"pixels":len(xs),"replayed":len(xs),"classification":"chroma nonadditive; no scalar attribution"};continue
        delta=total[p]-total[q];sign=np.sign(delta);dd=(direct[p]-direct[q])*sign;dg=(gi[p]-gi[q])*sign
        cls=classify(dd,dg)
        counts={k:int((cls==i).sum()) for i,k in enumerate(("direct_dominated","gi_dominated","mixed"))}
        result[code]={"pixels":len(xs),"replayed":len(xs),"counts":counts,"max_abs_contrast":float(abs(delta).max()),
                      "witnesses":[{"pixel":[int(xs[i]),int(ys[i])],"comparison":[int(other[i,1]),int(other[i,0])],"direct":float(dd[i]),"gi":float(dg[i]),"class":int(cls[i])} for i in np.argsort(best)[-16:][::-1]]}
    return {"scope":__doc__,"resolution":rr["resolution"],"report_sha256":digest(report/"report.json"),"hdr_sha256":digest(cap/"plane3.raw"),"zero_sha256":digest(zero/"plane3.raw"),"negative_nonleaf_gi_pixels":int(((d<1)&(em[:,:,3]<=1)&(negative>1e-5)).sum()),"masks":result}

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("capture");p.add_argument("zero");p.add_argument("report");p.add_argument("output");a=p.parse_args()
    r=evaluate(a.capture,a.zero,a.report)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    print(json.dumps({k:{x:y for x,y in v.items() if x!="witnesses"} for k,v in r["masks"].items()},indent=2));print("negative GI",r["negative_nonleaf_gi_pixels"])
