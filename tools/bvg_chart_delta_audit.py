"""Verify native chart-only HDR differences against independent chart lookup.

Require matched captured input buffers and unchanged chart geometry/metadata.
Predict the change, not the underlying physical irradiance. Unchanged
receivers must be bit-identical, except explicitly reported lookup uncertainty.
"""
import argparse,json
from pathlib import Path
import numpy as np
from visual_guardian_report import digest
from verify_bvg_mesh_chart import chart_lookup
from bvg_refine_surface_charts import plan

FILES=("camera.raw","plane0.raw","plane1.raw","plane2.raw","emission.raw","light_records.raw","shadow_depth.raw","point_depth.raw","visibility.raw","shadow_uniform.raw","raster_plane.raw")

def changed_charts(old,new):
    a=np.fromfile(old,"<u4");b=np.fromfile(new,"<u4")
    ar,_,am,_=plan(a,{0:1});br,_,bm,_=plan(b,{0:1})
    if a[2]!=b[2] or not np.array_equal(a[am:],b[bm:]):raise ValueError("chart count or metadata differs")
    changed=[]
    for r,s in zip(ar,br):
        i,q,face,w,h,off,_,_=r
        j,p,nface,nw,nh,no,_,_=s
        if i!=j or face!=nface or not np.array_equal(a[q+4:q+10],b[p+4:p+10]):raise ValueError("chart geometry differs")
        if (w,h)!=(nw,nh) or not np.array_equal(a[off:off+4*w*h],b[no:no+4*nw*nh]):changed.append(i)
    if not changed:raise ValueError("no changed charts")
    return changed

def evaluate(base,candidate,old,new,resolution):
    base,candidate=Path(base),Path(candidate)
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    hashes={f:digest(base/f) for f in FILES}
    for f,v in hashes.items():
        if digest(candidate/f)!=v:raise ValueError("unmatched input "+f)
    changed=changed_charts(old,new)
    def read(p,f,dt,ch):return np.fromfile(p/f,dt).reshape(h,w,ch)
    c=np.fromfile(base/"camera.raw","<f4").astype("f8").reshape(48,4)
    if c[46,0]!=1 or c[46,3]!=3:raise ValueError("chart GI required")
    a=read(base,"plane3.raw","<f4",4);b=read(candidate,"plane3.raw","<f4",4)
    if not np.array_equal(a[...,3],b[...,3]):raise ValueError("unmatched HDR depth")
    if not np.isfinite(a).all() or not np.isfinite(b).all():raise ValueError("nonfinite HDR")
    d=read(base,"plane2.raw","<f4",1)[...,0]
    n=read(base,"plane1.raw","<f2",4)[...,:3].astype("f8")
    n/=np.maximum(np.linalg.norm(n,axis=2,keepdims=True),1e-30)
    mat=read(base,"plane0.raw","u1",4).astype("f8")/255
    y,x=np.mgrid[:h,:w]
    pos=c[0,:3]+a[...,3,None]*(c[3,:3]+((x+.5)*c[4,2]*2-1)[...,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[...,None]*c[2,:3])
    ia,ea=chart_lookup(old,pos,n)
    ib,eb=chart_lookup(new,pos,n)
    if not np.array_equal(ia,ib):raise ValueError("chart membership changed")
    del pos,n
    selected=np.isin(ia,changed)&(d<1)
    if not selected.any():raise ValueError("no refined receivers")
    actual=b[...,:3].astype("f8")-a[...,:3]
    prediction=(eb-ea)*mat[...,:3]*(1-mat[...,3,None])/np.pi
    error=np.max(abs(actual-prediction),axis=2)
    outside=(~selected)&np.any(actual!=0,axis=2)
    # Geometry reconstruction can disagree at an exact chart boundary.
    # Do not silently exclude these cases: report all outside changes.
    over=error>1e-4
    return {"scope":__doc__.strip(),"resolution":resolution,"changed_charts":changed,"selected_receivers":int(selected.sum()),
            "actual_changed_pixels":int(np.any(actual!=0,axis=2).sum()),"outside_changed_pixels":int(outside.sum()),
            "max_outside_abs_delta":float(np.max(abs(actual[~selected]))),"max_abs_prediction_error":float(error.max()),
            "p99_selected_error":float(np.percentile(error[selected],99)),"over_1e_4":int(over.sum()),
            "worst":[{"pixel":[int(i%w),int(i//w)],"chart":int(ia.flat[i]),"error":float(error.flat[i])} for i in np.argsort(error.ravel())[-5:][::-1]],
            "old_field_sha256":digest(old),"new_field_sha256":digest(new),"matched_sha256":hashes,
            "base_hdr_sha256":digest(base/"plane3.raw"),"candidate_hdr_sha256":digest(candidate/"plane3.raw"),
            "passed":bool(not outside.any() and not over.any())}

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("base","candidate","old","new"):p.add_argument(k)
    p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--output",required=True)
    a=p.parse_args();r=evaluate(a.base,a.candidate,a.old,a.new,a.resolution)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    print(json.dumps({k:v for k,v in r.items() if k!="matched_sha256"},indent=2),flush=True)
    raise SystemExit(0 if r["passed"] else 1)
