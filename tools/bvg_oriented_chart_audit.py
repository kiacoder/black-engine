"""Independent native oriented-patch lookup and exact unchanged-region audit."""
import argparse,json
from pathlib import Path
import numpy as np
from visual_guardian_report import digest
from bvg_chart_delta_audit import FILES
from bvg_pack_oriented_charts import MAGIC,HEADER,RECORD,STRIDE,MAX_PATCHES,MAX_TEXELS,PLANE_TOL,UV_TOL
from bvg_gi_contact_chart_audit import fnv

def lookup(table,positions,geometric,shading):
    if len(table)<32 or table[0]!=MAGIC or table[1]!=len(table) or not 1<=table[2]<=MAX_PATCHES or not 1<=table[3]<=MAX_TEXELS:
        raise ValueError("invalid oriented table")
    count=int(table[2]);head=HEADER+RECORD*count
    if head+STRIDE*int(table[3])!=len(table):raise ValueError("invalid payload")
    shape=positions.shape[:-1]
    match=np.full(shape,-1,np.int32);best=np.full(shape,np.inf)
    energy=np.zeros((*shape,3),"f8");cursor=head
    lo,hi=table[8:14].view("<f4").astype("f8").reshape(2,3)
    broad=((positions>=lo-.0002)&(positions<=hi+.0002)).all(-1)
    ids=np.flatnonzero(broad.ravel())
    pos=positions.reshape(-1,3)[ids];gn=geometric.reshape(-1,3)[ids];sn=shading.reshape(-1,3)[ids]
    for i in range(count):
        q=HEADER+i*RECORD;o,u,v,n=table[q:q+12].view("<f4").astype("f8").reshape(4,3)
        w,h,off=map(int,table[q+12:q+15])
        if off!=cursor or min(w,h)<2 or max(w,h)>256 or cursor+STRIDE*w*h>len(table):raise ValueError("invalid patch record")
        cursor+=STRIDE*w*h
        e=table[off:cursor].view("<f4").reshape(h,w,6,3)
        if not np.isfinite(e).all() or np.any(e<0):raise ValueError("invalid patch energy")
        delta=pos-o;dist=abs(delta@n);lens=np.array([np.linalg.norm(u),np.linalg.norm(v)])
        if min(lens)<.0005:raise ValueError("invalid basis")
        uv=np.stack((delta@u,delta@v),axis=1)/(lens*lens)
        tol=UV_TOL/lens
        ok=(gn@n>=.9995)&(sn@n>=.90)&(dist<=PLANE_TOL)&(dist<best.ravel()[ids])&((uv>=-tol)&(uv<=1+tol)).all(1)
        ix=ids[ok]
        if not len(ix):continue
        xy=np.clip(uv[ok],0,1)*[w-1,h-1];a=np.floor(xy).astype(int);b=np.minimum(a+1,[w-1,h-1]);t=xy-a
        u0=t[:,0,None,None];v0=t[:,1,None,None]
        lobe=(e[a[:,1],a[:,0]]*(1-u0)+e[a[:,1],b[:,0]]*u0)*(1-v0)+(e[b[:,1],a[:,0]]*(1-u0)+e[b[:,1],b[:,0]]*u0)*v0
        weights=sn[ok]**2;face=np.arange(3)[None,:]*2+(sn[ok]<0)
        energy.reshape(-1,3)[ix]=(lobe[np.arange(len(ix))[:,None],face]*weights[:,:,None]).sum(1)
        match.ravel()[ix]=i;best.ravel()[ix]=dist[ok]
    if cursor!=len(table):raise ValueError("unused payload")
    return match,energy

def evaluate(base,candidate,control,field,charts,oriented,resolution,transition=None):
    base,candidate,control=map(Path,(base,candidate,control))
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    hashes={f:digest(base/f) for f in FILES}
    for f,v in hashes.items():
        if digest(candidate/f)!=v:raise ValueError("unmatched input "+f)
        if f!="camera.raw" and digest(control/f)!=v:raise ValueError("unmatched GI zero "+f)
    c=np.fromfile(base/"camera.raw","<f4").astype("f8").reshape(48,4)
    cc=np.fromfile(control/"camera.raw","<f4").astype("f8").reshape(48,4);c0=c.copy();c0[46,0]=0
    if c[46,0]!=1 or c[46,3]!=3 or not np.array_equal(c0,cc):raise ValueError("camera policy mismatch")
    table=np.fromfile(oriented,"<u4")
    if list(table[4:8])!=fnv(np.fromfile(field,"<u4"))+fnv(np.fromfile(charts,"<u4")):raise ValueError("field fingerprint mismatch")
    def read(p,f,dt,ch):return np.fromfile(p/f,dt).reshape(h,w,ch)
    a=read(base,"plane3.raw","<f4",4);b=read(candidate,"plane3.raw","<f4",4);z=read(control,"plane3.raw","<f4",4)
    if not np.array_equal(a[...,3],b[...,3]) or not np.array_equal(a[...,3],z[...,3]):raise ValueError("depth mismatch")
    depth=read(base,"plane2.raw","<f4",1)[...,0]
    normal=read(base,"plane1.raw","<f2",4)[...,:3].astype("f8")
    normal/=np.maximum(np.linalg.norm(normal,axis=-1,keepdims=True),1e-30)
    sl=read(base,"raster_plane.raw","<f2",4).astype("f8")
    y,x=np.mgrid[:h,:w];ray=c[3,:3]+((x+.5)*c[4,2]*2-1)[...,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[...,None]*c[2,:3]
    pos=c[0,:3]+a[...,3,None]*ray
    dd=-a[...,3,None]*sl[...,:2]/1024/(depth-c[4,0])[...,None]
    dx=ray*dd[...,0,None]+2*c[4,2]*c[1,:3]*a[...,3,None]
    dy=ray*dd[...,1,None]+2*c[4,3]*c[2,:3]*a[...,3,None]
    gn=np.cross(dx,dy);gn/=np.maximum(np.linalg.norm(gn,axis=-1,keepdims=True),1e-30)
    gn[(gn*normal).sum(-1)<0]*=-1;gn[(sl[...,3]<.5)|(depth>=1)]=0
    match,energy=lookup(table,pos,gn,normal)
    selected=(match>=0)&(depth<1)
    if not selected.any():raise ValueError("no selected receivers")
    if np.any(pos[selected,0]>c[46,1]) or np.any(read(base,"emission.raw","<f2",4)[selected,3]>1):raise ValueError("unsupported oriented receivers")
    mat=read(base,"plane0.raw","u1",4).astype("f8")/255
    factor=mat[...,:3]*(1-mat[...,3,None])/np.pi
    expected=energy*factor;actual=b[...,:3].astype("f8")-z[...,:3]
    error=np.max(abs(actual-expected),axis=-1)
    outside=(~selected)&np.any(a[...,:3]!=b[...,:3],axis=-1)
    result={"scope":__doc__.strip(),"resolution":resolution,"selected":int(selected.sum()),"actual_changed":int(np.any(a[...,:3]!=b[...,:3],axis=-1).sum()),
            "outside_changed":int(outside.sum()),"max_selected_error":float(error[selected].max()),"over_1e_4":int((error[selected]>1e-4).sum()),
            "selected_by_patch":{str(i):int((match==i).sum()) for i in np.unique(match[selected])},
            "passed":bool(not outside.any() and not (error[selected]>1e-4).any()),"matched_sha256":hashes,"oriented_sha256":digest(oriented)}
    if transition:
        r=json.loads(Path(transition).read_text());l=np.array([.2126,.7152,.0722]);den=np.maximum(mat[...,:3]@l,.035)
        ap=(a[...,:3].astype("f8")-z[...,:3])@l/den;bp=actual@l/den;rows=[]
        if r["resolution"]!=resolution or r["capture_hdr_sha256"]!=digest(base/"plane3.raw") or r["control_hdr_sha256"]!=digest(control/"plane3.raw"):raise ValueError("transition evidence mismatch")
        for q in r["rows"]:
            x,y=q["pixel"];xx,yy=q["outward_pixel"];reference=q["oriented_gi_contrast"]
            old=float(ap[y,x]-ap[yy,xx]);new=float(bp[y,x]-bp[yy,xx])
            rows.append({"pixel":[x,y],"outward_pixel":[xx,yy],"patches":[int(match[y,x]),int(match[yy,xx])],"old":old,"new":new,"reference":reference,"old_error":abs(old-reference),"new_error":abs(new-reference)})
        result["transition"]={"pairs":len(rows),"old_mean_error":float(np.mean([q["old_error"] for q in rows])),"new_mean_error":float(np.mean([q["new_error"] for q in rows])),"same_sign_as_reference":sum(q["new"]*q["reference"]>0 for q in rows),"rows":rows}
    return result

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("base","candidate","control","field","charts","oriented"):p.add_argument(k)
    p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--transition");p.add_argument("--output",required=True)
    a=p.parse_args();r=evaluate(a.base,a.candidate,a.control,a.field,a.charts,a.oriented,a.resolution,a.transition)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    print(json.dumps({k:v if k!="transition" else {j:z for j,z in v.items() if j!="rows"} for k,v in r.items() if k!="matched_sha256"},indent=2),flush=True)
    raise SystemExit(0 if r["passed"] else 1)
