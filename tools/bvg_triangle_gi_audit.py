"""Independent triangular GI lattice interpolation and native difference audit."""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_pack_triangle_gi import MAGIC,HEADER,RECORD,STRIDE
from bvg_oriented_chart_audit import lookup as rect_lookup
from bvg_chart_delta_audit import FILES
from bvg_gi_contact_chart_audit import fnv
from visual_guardian_report import digest
from bvg_lighting import LUMA

def lattice_index(n,p):
    return p[...,1]*(n+1)-p[...,1]*(p[...,1]-1)//2+p[...,0]

def interpolate(e,n,uv):
    q=np.asarray(uv)*n;p=np.floor(q).astype(int);f=q-p
    a=p.copy();b=p.copy();c=p.copy()
    w=np.zeros((len(p),3),"f8");w[:,0]=1
    inside=p.sum(1)<n
    lower=inside&((f.sum(1)<=1)|(p.sum(1)==n-1))
    upper=inside&~lower
    b[inside,0]+=1;c[inside,1]+=1;a[upper]+=1
    w[lower]=np.column_stack((np.maximum(0,1-f[lower].sum(1)),f[lower]))
    w[upper]=np.column_stack((f[upper].sum(1)-1,1-f[upper,1],1-f[upper,0]))
    w/=w.sum(1,keepdims=True)
    return sum(e[lattice_index(n,t)]*w[:,i,None,None] for i,t in enumerate((a,b,c)))

def lookup(t,pos,gn,sn,exclude):
    if len(t)<32 or t[0] not in (MAGIC,0x42544732) or t[1]!=len(t) or not 1<=t[2]<=64 or not 1<=t[3]<=32768:raise ValueError("table")
    shape=pos.shape[:-1];match=np.full(shape,-1,np.int32);best=np.full(shape,np.inf);energy=np.zeros((*shape,3),"f8")
    lo,hi=t[8:14].view("<f4").astype("f8").reshape(2,3)
    broad=((pos>=lo-.0002)&(pos<=hi+.0002)).all(-1)&~exclude
    ids=np.flatnonzero(broad.ravel())
    points=pos.reshape(-1,3)[ids];g=gn.reshape(-1,3)[ids];s=sn.reshape(-1,3)[ids]
    cursor=HEADER+RECORD*int(t[2])
    for i in range(int(t[2])):
        p=HEADER+RECORD*i;o,u,v,n=t[p:p+12].view("<f4").astype("f8").reshape(4,3)
        k,off=map(int,t[p+12:p+14]);count=(k+1)*(k+2)//2
        if not 1<=k<=128 or off!=cursor or cursor+STRIDE*count>len(t):raise ValueError("record")
        cursor+=STRIDE*count
        e=t[off:cursor].view("<f4").reshape(count,6,3)
        if not np.isfinite(e).all() or np.any(e<0):raise ValueError("energy")
        d=points-o;dist=abs(d@n);area=np.cross(u,v)@n
        if area<=0:raise ValueError("winding")
        uv=np.column_stack((np.cross(d,v)@n,np.cross(u,d)@n))/area
        tol=.00002*np.array([np.linalg.norm(v),np.linalg.norm(u),np.linalg.norm(u-v)])/area
        ok=(g@n>=.9995)&(s@n>=.80)&(dist<=.00015)&(dist<best.ravel()[ids])&(uv[:,0]>=-tol[0])&(uv[:,1]>=-tol[1])&(uv.sum(1)<=1+tol[2])
        ix=ids[ok]
        if not len(ix):continue
        coord=np.maximum(uv[ok],0);coord/=np.maximum(1,coord.sum(1,keepdims=True))
        mode=int(t[p+14])
        if t[0]==0x42544732:
            if mode not in (1,2):raise ValueError("warp mode")
            bary=np.maximum(np.column_stack((1-coord.sum(1),coord)),0)
            bary=bary**(2/3 if mode==1 else .5)
            coord=(bary/bary.sum(1,keepdims=True))[:,1:]
        elif mode:raise ValueError("unexpected warp")
        l=interpolate(e,k,coord)
        face=np.arange(3)[None,:]*2+(s[ok]<0)
        energy.reshape(-1,3)[ix]=(l[np.arange(len(ix))[:,None],face]*s[ok,:,None]**2).sum(1)
        match.ravel()[ix]=i;best.ravel()[ix]=dist[ok]
    if cursor!=len(t):raise ValueError("unused payload")
    return match,energy

def evaluate(base,candidate,control,oriented,charts,triangle,resolution,witness=None):
    base,candidate,control=map(Path,(base,candidate,control));w,h=(1280,720) if resolution=="720p" else (1920,1080)
    hashes={f:digest(base/f) for f in FILES}
    for f,v in hashes.items():
        if digest(candidate/f)!=v:raise ValueError("input mismatch "+f)
        if f!="camera.raw" and digest(control/f)!=v:raise ValueError("control mismatch "+f)
    c=np.fromfile(base/"camera.raw","<f4").astype("f8").reshape(48,4)
    cc=np.fromfile(control/"camera.raw","<f4").astype("f8").reshape(48,4);c0=c.copy();c0[46,0]=0
    if c[46,0]!=1 or c[46,3]!=3 or not np.array_equal(c0,cc):raise ValueError("camera")
    t=np.fromfile(triangle,"<u4");rect=np.fromfile(oriented,"<u4")
    if list(t[4:8])!=fnv(rect)+fnv(np.fromfile(charts,"<u4")):raise ValueError("fingerprint")
    def read(p,f,dt,ch):return np.fromfile(p/f,dt).reshape(h,w,ch)
    a=read(base,"plane3.raw","<f4",4);b=read(candidate,"plane3.raw","<f4",4);z=read(control,"plane3.raw","<f4",4)
    if not np.array_equal(a[...,3],b[...,3]) or not np.array_equal(a[...,3],z[...,3]):raise ValueError("depth")
    d=read(base,"plane2.raw","<f4",1)[...,0]
    sn=read(base,"plane1.raw","<f2",4)[...,:3].astype("f8");sn/=np.maximum(np.linalg.norm(sn,axis=-1,keepdims=True),1e-30)
    sl=read(base,"raster_plane.raw","<f2",4).astype("f8")
    y,x=np.mgrid[:h,:w];ray=c[3,:3]+((x+.5)*c[4,2]*2-1)[...,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[...,None]*c[2,:3]
    pos=c[0,:3]+a[...,3,None]*ray
    dd=-a[...,3,None]*sl[...,:2]/1024/(d-c[4,0])[...,None]
    dx=ray*dd[...,0,None]+2*c[4,2]*c[1,:3]*a[...,3,None];dy=ray*dd[...,1,None]+2*c[4,3]*c[2,:3]*a[...,3,None]
    gn=np.cross(dx,dy);gn/=np.maximum(np.linalg.norm(gn,axis=-1,keepdims=True),1e-30);gn[(gn*sn).sum(-1)<0]*=-1;gn[(sl[...,3]<.5)|(d>=1)]=0
    rm,_=rect_lookup(rect,pos,gn,sn)
    match,e=lookup(t,pos,gn,sn,(rm>=0)|(d>=1))
    sel=match>=0
    if not sel.any() or np.any(pos[sel,0]>c[46,1]) or np.any(read(base,"emission.raw","<f2",4)[sel,3]>1):raise ValueError("unsupported receivers")
    mat=read(base,"plane0.raw","u1",4).astype("f8")/255
    pred=e*mat[...,:3]*(1-mat[...,3,None])/np.pi
    before=a[...,:3].astype("f8")-z[...,:3];after=b[...,:3].astype("f8")-z[...,:3]
    err=np.max(abs(after-pred),axis=-1);changed=np.any(a[...,:3]!=b[...,:3],axis=-1)
    result={"scope":__doc__.strip(),"resolution":resolution,"selected":int(sel.sum()),"actual_changed":int(changed.sum()),"outside_changed":int((changed&~sel).sum()),"rectangle_changed":int((changed&(rm>=0)).sum()),"max_lookup_error":float(err[sel].max()),"over_1e_4":int((err[sel]>1e-4).sum()),"selected_by_triangle":{str(i):int((match==i).sum()) for i in np.unique(match[sel])},"matched_sha256":hashes,"triangle_sha256":digest(triangle),"passed":bool(not (changed&~sel).any() and not (err[sel]>1e-4).any())}
    if witness:
        r=json.loads(Path(witness).read_text())
        if r["resolution"]!=resolution or r["new_hdr_sha256"]!=digest(base/"plane3.raw"):raise ValueError("witness mismatch")
        unique={tuple(v["pixel"]):v for q in r["rows"] for v in q["witness"]}
        rows=[]
        for (x,y),v in unique.items():
            den=max(float(mat[y,x,:3]@LUMA),.035);old=float(before[y,x]@LUMA/den);new=float(after[y,x]@LUMA/den);ref=v["oriented_reference"]
            rows.append({"pixel":[x,y],"triangle":int(match[y,x]),"old":old,"new":new,"reference":ref,"old_error":abs(old-ref),"new_error":abs(new-ref)})
        chosen=[q for q in rows if q["triangle"]>=0]
        result["witness"]={"samples":len(chosen),"old_mean_error":float(np.mean([q["old_error"] for q in chosen])) if chosen else None,"new_mean_error":float(np.mean([q["new_error"] for q in chosen])) if chosen else None,"rows":rows}
    return result

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("base","candidate","control","oriented","charts","triangle"):p.add_argument(k)
    p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--witness");p.add_argument("--output",required=True)
    a=p.parse_args();r=evaluate(a.base,a.candidate,a.control,a.oriented,a.charts,a.triangle,a.resolution,a.witness)
    with Path(a.output).open("x",encoding="utf-8") as file:json.dump(r,file,indent=2,allow_nan=False)
    print(json.dumps({k:v if k!="witness" else {j:z for j,z in v.items() if j!="rows"} for k,v in r.items() if k!="matched_sha256"},indent=2))
    raise SystemExit(0 if r["passed"] else 1)
