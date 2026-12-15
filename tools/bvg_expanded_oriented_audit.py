"""Native expansion isolation, source-normal checks, and receiver integration.

Checks all newly matched pixels against the packed lookup and compares a
deterministic spatial sample against the same regional model at actual
receiver positions. Not a path-traced physical reference.
"""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_oriented_chart_audit import lookup,FILES
from bvg_pack_oriented_charts import HEADER,RECORD,STRIDE
from bvg_gi_contact_chart_audit import field_inputs,fnv
from bvg_xray import pick
from visual_guardian_report import digest

def preserved(old,new):
    a,b=map(lambda p:np.fromfile(p,"<u4"),(old,new))
    if len(a)<32 or len(b)<32 or a[0]!=b[0] or not 1<=a[2]<b[2]<=64 or not np.array_equal(a[4:8],b[4:8]):raise ValueError("table mismatch")
    for i in range(int(a[2])):
        q=HEADER+i*RECORD
        if not np.array_equal(a[q:q+14],b[q:q+14]) or a[q+15]!=b[q+15]:raise ValueError("prior geometry changed")
        w,h,off=map(int,a[q+12:q+15]);no=int(b[q+14])
        if not np.array_equal(a[off:off+STRIDE*w*h],b[no:no+STRIDE*w*h]):raise ValueError("prior lobes changed")
    return int(a[2])

def evaluate(base,candidate,control,field,charts,old,new,root,manifest,resolution,samples_per_patch=4):
    if not 1<=samples_per_patch<=8:raise ValueError("sample limit")
    base,candidate,control=map(Path,(base,candidate,control))
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    hashes={f:digest(base/f) for f in FILES}
    for f,v in hashes.items():
        if digest(candidate/f)!=v:raise ValueError("unmatched input "+f)
        if f!="camera.raw" and digest(control/f)!=v:raise ValueError("control mismatch "+f)
    c=np.fromfile(base/"camera.raw","<f4").astype("f8").reshape(48,4)
    cc=np.fromfile(control/"camera.raw","<f4").astype("f8").reshape(48,4);c0=c.copy();c0[46,0]=0
    if c[46,0]!=1 or c[46,3]!=3 or not np.array_equal(c0,cc):raise ValueError("camera mismatch")
    nprior=preserved(old,new);t=np.fromfile(new,"<u4");f,params=field_inputs(field)
    if list(t[4:8])!=fnv(f)+fnv(np.fromfile(charts,"<u4")):raise ValueError("field fingerprint")
    meta=json.loads(Path(new).with_suffix(".json").read_text())
    if meta["output_sha256"]!=digest(new) or meta["manifest_sha256"]!=digest(manifest) or len(meta["sources"])!=int(t[2]):raise ValueError("source provenance")
    def read(p,f,dt,ch):return np.fromfile(p/f,dt).reshape(h,w,ch)
    a=read(base,"plane3.raw","<f4",4);b=read(candidate,"plane3.raw","<f4",4);z=read(control,"plane3.raw","<f4",4)
    if not np.array_equal(a[...,3],b[...,3]) or not np.array_equal(a[...,3],z[...,3]):raise ValueError("depth mismatch")
    d=read(base,"plane2.raw","<f4",1)[...,0]
    normal=read(base,"plane1.raw","<f2",4)[...,:3].astype("f8");normal/=np.maximum(np.linalg.norm(normal,axis=-1,keepdims=True),1e-30)
    sl=read(base,"raster_plane.raw","<f2",4).astype("f8")
    y,x=np.mgrid[:h,:w];ray=c[3,:3]+((x+.5)*c[4,2]*2-1)[...,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[...,None]*c[2,:3]
    pos=c[0,:3]+a[...,3,None]*ray
    dd=-a[...,3,None]*sl[...,:2]/1024/(d-c[4,0])[...,None]
    dx=ray*dd[...,0,None]+2*c[4,2]*c[1,:3]*a[...,3,None]
    dy=ray*dd[...,1,None]+2*c[4,3]*c[2,:3]*a[...,3,None]
    gn=np.cross(dx,dy);gn/=np.maximum(np.linalg.norm(gn,axis=-1,keepdims=True),1e-30);gn[(gn*normal).sum(-1)<0]*=-1;gn[(sl[...,3]<.5)|(d>=1)]=0
    match,energy=lookup(t,pos,gn,normal)
    sel=(match>=nprior)&(d<1);oldsel=(match>=0)&(match<nprior)&(d<1)
    if not sel.any():raise ValueError("no new coverage")
    if np.any(pos[sel,0]>c[46,1]) or np.any(read(base,"emission.raw","<f2",4)[sel,3]>1):raise ValueError("unsupported receiver")
    mat=read(base,"plane0.raw","u1",4).astype("f8")/255;factor=mat[...,:3]*(1-mat[...,3,None])/np.pi
    before=a[...,:3].astype("f8")-z[...,:3];after=b[...,:3].astype("f8")-z[...,:3]
    err=np.max(abs(after-energy*factor),axis=-1)
    changed=np.any(a[...,:3]!=b[...,:3],axis=-1)
    selected=[];cache={};skipped=[]
    for i in np.unique(match[sel]):
        ids=np.flatnonzero(match.ravel()==i)
        # Spatially distributed, deterministic index positions; not selected by error.
        for ix in ids[np.unique(np.linspace(0,len(ids)-1,min(len(ids),samples_per_patch)).astype(int))]:
            yy,xx=divmod(int(ix),w)
            hits=pick(root,manifest,c[0,:3],ray[yy,xx],float(a[yy,xx,3]),cache)
            src=meta["sources"][int(i)]
            hit=next((v for v in hits if v["alpha_mode"]=="OPAQUE" and v["depth_error"]<=.002 and v["instance_id"]==src["instance"] and v["triangle"] in src["triangles"]),None)
            if hit is None:skipped.append({"pixel":[xx,yy],"patch":int(i),"reason":"unmatched source triangle"});continue
            g=np.array(hit["geometric_normal"]);g/=np.linalg.norm(g)
            if g@normal[yy,xx]<0:g=-g
            selected.append((xx,yy,int(i),g,hit))
    if not selected:raise ValueError("no mesh matched samples")
    xx=np.array([v[0] for v in selected]);yy=np.array([v[1] for v in selected])
    from bvg_oriented_gi import integrate_oriented
    ref=integrate_oriented(pos[yy,xx],np.array([v[3] for v in selected]),normal[yy,xx],256,.35,*params)*factor[yy,xx]
    l=np.array([.2126,.7152,.0722]);den=np.maximum(mat[yy,xx,:3]@l,.035)
    ref=ref@l/den;be=before[yy,xx]@l/den;af=after[yy,xx]@l/den
    rows=[]
    for i,(px,py,patch,g,hit) in enumerate(selected):
        rows.append({"pixel":[px,py],"patch":patch,"asset":meta["sources"][patch]["asset"],"source":hit,
                     "old":float(be[i]),"new":float(af[i]),"reference":float(ref[i]),"old_error":float(abs(be[i]-ref[i])),"new_error":float(abs(af[i]-ref[i]))})
    assets={}
    for asset in sorted({s["asset"] for s in meta["sources"][nprior:]}):
        ids=[i for i,s in enumerate(meta["sources"]) if i>=nprior and s["asset"]==asset]
        subset=[q for q in rows if q["asset"]==asset]
        assets[asset]={"patches":len(ids),"visible_patches":sum(int(i) in ids for i in np.unique(match[sel])),"pixels":int(np.isin(match,ids).sum()),"samples":len(subset),
                       "old_mean_error":float(np.mean([q["old_error"] for q in subset])) if subset else None,
                       "new_mean_error":float(np.mean([q["new_error"] for q in subset])) if subset else None}
    return {"scope":__doc__.strip(),"resolution":resolution,"prior_patches":nprior,"new_patches":int(t[2])-nprior,"new_receivers":int(sel.sum()),"prior_receivers":int(oldsel.sum()),
            "actual_changed":int(changed.sum()),"outside_changed":int((changed&~sel).sum()),"prior_changed":int((changed&oldsel).sum()),"max_lookup_error":float(err[sel].max()),"lookup_over_1e_4":int((err[sel]>1e-4).sum()),
            "samples":len(rows),"skipped":skipped,"old_mean_error":float(abs(be-ref).mean()),"new_mean_error":float(abs(af-ref).mean()),"assets":assets,"rows":rows,
            "passed":bool(not (changed&~sel).any() and not (err[sel]>1e-4).any()),"matched_sha256":hashes,"old_sha256":digest(old),"new_sha256":digest(new),"manifest_sha256":digest(manifest)}

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("base","candidate","control","field","charts","old","new","root","manifest"):p.add_argument(k,type=Path)
    p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--samples-per-patch",type=int,default=4);p.add_argument("--output",type=Path,required=True)
    a=p.parse_args();r=evaluate(a.base,a.candidate,a.control,a.field,a.charts,a.old,a.new,a.root,a.manifest,a.resolution,a.samples_per_patch)
    with a.output.open("x",encoding="utf-8") as file:json.dump(r,file,indent=2,allow_nan=False)
    print(json.dumps({k:v for k,v in r.items() if k not in ("rows","matched_sha256")},indent=2),flush=True)
    raise SystemExit(0 if r["passed"] else 1)
