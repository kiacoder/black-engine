"""Archived CPU counterfactual for BTG2, never writes a fake native capture."""
import json,sys
from pathlib import Path
import numpy as np
from bvg_triangle_gi_audit import lookup,rect_lookup
from bvg_lighting import analyze,components,POLICY,LUMA
from visual_guardian_report import digest
def evaluate(base,control,prior,warped,oriented,resolution,witness):
    base,control=Path(base),Path(control);w,h=(1280,720) if resolution=="720p" else (1920,1080)
    def read(f,dt,ch):return np.fromfile(base/f,dt).reshape(h,w,ch)
    c=np.fromfile(base/"camera.raw","<f4").astype("f8").reshape(48,4)
    a=read("plane3.raw","<f4",4);z=np.fromfile(control/"plane3.raw","<f4").reshape(h,w,4)
    d=read("plane2.raw","<f4",1)[...,0]
    n0=read("plane1.raw","<f2",4).astype("f4")
    sn=n0[...,:3].astype("f8");sn/=np.maximum(np.linalg.norm(sn,axis=-1,keepdims=True),1e-30)
    sl=read("raster_plane.raw","<f2",4).astype("f8")
    y,x=np.mgrid[:h,:w];ray=c[3,:3]+((x+.5)*c[4,2]*2-1)[...,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[...,None]*c[2,:3]
    pos=c[0,:3]+a[...,3,None]*ray
    dd=-a[...,3,None]*sl[...,:2]/1024/(d-c[4,0])[...,None]
    dx=ray*dd[...,0,None]+2*c[4,2]*c[1,:3]*a[...,3,None];dy=ray*dd[...,1,None]+2*c[4,3]*c[2,:3]*a[...,3,None]
    gn=np.cross(dx,dy);gn/=np.maximum(np.linalg.norm(gn,axis=-1,keepdims=True),1e-30);gn[(gn*sn).sum(-1)<0]*=-1;gn[(sl[...,3]<.5)|(d>=1)]=0
    rm,_=rect_lookup(np.fromfile(oriented,"<u4"),pos,gn,sn)
    old,eo=lookup(np.fromfile(prior,"<u4"),pos,gn,sn,(rm>=0)|(d>=1))
    new,en=lookup(np.fromfile(warped,"<u4"),pos,gn,sn,(rm>=0)|(d>=1))
    if not np.array_equal(old,new):raise ValueError("coverage changed")
    sel=new>=0
    mat=read("plane0.raw","u1",4).astype("f4")/255;em=read("emission.raw","<f2",4).astype("f4")
    factor=mat[...,:3]*(1-mat[...,3,None])/np.pi
    expected=eo[sel]*factor[sel]
    if np.max(abs(a[sel,:3]-z[sel,:3]-expected))>1e-4:raise ValueError("archived triangle lookup mismatch")
    pred=a[...,:3].copy();pred[sel]=z[sel,:3]+en[sel]*factor[sel]
    del pos,ray,dx,dy,gn,sl,sn,eo,en,old,new,rm
    sun=read("visibility.raw","u1",4)[...,0].astype("f4")/255
    report={"scope":"Archived CPU counterfactual only, not a native BTG2 render","resolution":resolution,"selected":int(sel.sum()),"prior_sha256":digest(prior),"warped_sha256":digest(warped)}
    for label,img in (("archived",a[...,:3]),("estimated",pred)):
        scores,_=analyze(img,mat,n0,d,sun,em[...,:3],direct=z[...,:3],leaf=em[...,3]>1)
        report[label]={}
        for k,score in scores.items():
            threshold=1 if k in ("BVG-LFX-007","BVG-LFX-009") else max(3,round(POLICY["min_component_pixels_720p"]*(h/720)**2))
            mask,_,_=components(score,threshold);report[label][k]=int(mask.sum())
    r=json.loads(Path(witness).read_text());den=np.maximum(mat[...,:3]@LUMA,.035)
    if r["resolution"]!=resolution:raise ValueError("witness resolution")
    unique={tuple(v["pixel"]):v for q in r["rows"] for v in q["witness"]}
    rows=[]
    for (x,y),v in unique.items():
        if not sel[y,x]:continue
        oldv=float((a[y,x,:3]-z[y,x,:3])@LUMA/den[y,x]);newv=float((pred[y,x]-z[y,x,:3])@LUMA/den[y,x]);ref=v["reference_gi"]
        rows.append((abs(oldv-ref),abs(newv-ref)))
    report["witness_samples"]=len(rows);report["witness_old_mean_error"]=float(np.mean([v[0] for v in rows]));report["witness_new_mean_error"]=float(np.mean([v[1] for v in rows]))
    return report
if __name__=="__main__":
    p=Path("artifacts/visual_guardian");root=Path("artifacts/project-horizon/analysis/gi_quality_v31_operations_repaired")
    for res,zero in (("720p","v20_matched_zero_720p"),("1080p","v23_triangle_zero_1080p")):
        r=evaluate(p/("v23_triangle_gi_"+res)/"capture",p/zero/"capture",root/"surface_triangle_runtime.field",root/"surface_triangle_warped_runtime.field",root/"surface_oriented_expanded_runtime.field",res,p/f"v24_sharp_boundary_reference_{res}.json")
        with (p/f"v24_warped_cpu_preview_{res}.json").open("x",encoding="utf-8") as file:json.dump(r,file,indent=2,allow_nan=False)
        print(r,flush=True)
