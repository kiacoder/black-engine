"""Audit conservative GI shell candidate reduction on archived native receivers.

Workload counts are CPU reconstructions, not hardware counters. The native
comparison uses same-binary on/reference captures with exact input matching.
"""
import argparse,json
from pathlib import Path
import numpy as np
from visual_guardian_report import digest
from bvg_chart_delta_audit import FILES
from bvg_oriented_chart_audit import lookup as rect_lookup
from bvg_triangle_gi_audit import lookup as triangle_lookup
from verify_bvg_mesh_chart import chart_lookup
from bvg_holdout_view import timing

def shell_layout(source,packed):
    f=np.fromfile(source,"<u4");g=np.fromfile(packed,"<u4")
    if len(f)<16 or f[0]!=0x47495738 or f[1]!=len(f) or not np.array_equal(f,g[:len(f)]):raise ValueError("source provenance")
    dims=np.array([(int(f[15])>>(8*i))&255 for i in range(3)])
    sub=(dims-1)*8;cells=int(np.prod(sub))
    faces=2*sum(int(sub[i]*sub[(i+1)%3]) for i in range(3))
    start=int(f[4])+96*int(f[5]);cert=f[start:start+cells]
    tab=f[start+cells:start+17*cells].reshape(cells,8,2);idx=f[start+17*cells:]
    h=len(f)
    if not np.array_equal(g[h:h+4],[0x42475631,len(g)-h,faces*8,8800]):raise ValueError("shell ABI")
    narrow=g[h+4:h+4+16*faces].reshape(faces,8,2);ni=g[h+4+16*faces:]
    return f,dims,sub,cert,tab,idx,narrow,ni

def workload(cap,source,packed,charts,rect,tri,resolution,refinement=None):
    cap=Path(cap);w,h=(1280,720) if resolution=="720p" else (1920,1080)
    f,dims,sub,cert,tab,idx,narrow,ni=shell_layout(source,packed)
    c=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
    def read(name,dt,ch):return np.fromfile(cap/name,dt).reshape(h,w,ch)
    d=read("plane2.raw","<f4",1)[...,0].astype("f8")
    a=read("plane3.raw","<f4",4);sn=read("plane1.raw","<f2",4)[...,:3].astype("f8");sn/=np.maximum(np.linalg.norm(sn,axis=-1,keepdims=True),1e-30)
    sl=read("raster_plane.raw","<f2",4).astype("f8")
    y,x=np.mgrid[:h,:w];ray=c[3,:3]+((x+.5)*c[4,2]*2-1)[...,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[...,None]*c[2,:3]
    pos=c[0,:3]+a[...,3,None]*ray
    dd=-a[...,3,None]*sl[...,:2]/1024/(d-c[4,0])[...,None]
    dx=ray*dd[...,0,None]+2*c[4,2]*c[1,:3]*a[...,3,None];dy=ray*dd[...,1,None]+2*c[4,3]*c[2,:3]*a[...,3,None]
    gn=np.cross(dx,dy);gn/=np.maximum(np.linalg.norm(gn,axis=-1,keepdims=True),1e-30);gn[(gn*sn).sum(-1)<0]*=-1;gn[(sl[...,3]<.5)|(d>=1)]=0
    rm,_=rect_lookup(np.fromfile(rect,"<u4"),pos,gn,sn)
    tm,_=triangle_lookup(np.fromfile(tri,"<u4"),pos,gn,sn,(rm>=0)|(d>=1))
    am,_=chart_lookup(charts,pos,sn)
    mat=read("plane0.raw","u1",4).astype("f4")/255
    origin=f[8:11].view("<f4").astype("f8");spacing=f[12:15].view("<f4").astype("f8");bias=float(f[11:12].view("<f4")[0])
    inside=((pos>=origin-.03)&(pos<=origin+spacing*(dims-1)+.03)).all(-1)
    select=(d<1)&(rm<0)&(tm<0)&(am<0)&inside&(mat[...,3]<.999)&((mat[...,:3]**2).sum(-1)>3e-12)
    yy,xx=np.where(select);p=pos[yy,xx];s=sn[yy,xx]
    # Original paired and repaired one-sided geometric normal, independent FP64.
    def reconstruct(y,x):
        dist=c[4,1]/(np.where(d[y,x]<1,d[y,x],.999999)-c[4,0])
        r=c[3,:3]+((x+.5)*c[4,2]*2-1)[:,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[:,None]*c[2,:3]
        return c[0,:3]+r*dist[:,None],dist
    pp,z=reconstruct(yy,xx);p0,z0=reconstruct(yy,xx&~1);p1,z1=reconstruct(yy,(xx&~1)+1)
    p2,z2=reconstruct(yy&~1,xx);p3,z3=reconstruct((yy&~1)+1,xx)
    dx=p1-p0;dy=p3-p2;ddx=z1-z0;ddy=z3-z2
    bad=np.maximum(abs(ddx),abs(ddy))>np.maximum(.04,z*.025)
    for axis,coord,der,grad,bound in ((0,xx,ddx,dx,w),(1,yy,ddy,dy,h)):
        sign=1-2*(coord&1);other=coord-sign
        ids=np.flatnonzero(bad&(other>=0)&(other<bound))
        y2=yy[ids] if axis==0 else other[ids];x2=other[ids] if axis==0 else xx[ids]
        v,vz=reconstruct(y2,x2);alt=(z[ids]-vz)*sign[ids]
        keep=(d[y2,x2]<1)&(abs(alt)<abs(der[ids]));ix=ids[keep]
        der[ix]=alt[keep];grad[ix]=(pp[ix]-v[keep])*sign[ix,None]
    g=np.cross(dx,dy);ln=(g*g).sum(1)
    good=(np.maximum(abs(ddx),abs(ddy))<=np.maximum(.04,z*.025))&(ln>=1e-14)
    g/=np.maximum(np.sqrt(ln)[:,None],1e-30);g[~good]=s[~good];g[(g*s).sum(1)<0]*=-1
    ro=p+g*bias;u=(p-origin)/spacing;below=u<0;above=u>dims-1;edge=(below|above).any(1)
    u=np.clip(u,0,dims-1);cell=np.minimum(u.astype(int),dims-2);q=u-cell;xyz=cell*8+np.minimum((q*8).astype(int),7)
    ci=(xyz[:,2]*sub[1]+xyz[:,1])*sub[0]+xyz[:,0]
    old=tab[ci,:,1];bounded=np.all(old!=0xffffffff,axis=1)
    nface=np.full(len(ci),-1)
    for axis in range(3):
        a,b=(axis+1)%3,(axis+2)%3;side=above[:,axis].astype(int)
        dist=(ro[:,axis]-(origin[axis]+side*spacing[axis]*(dims[axis]-1)))*(2*side-1)
        valid=bounded&((below|above).sum(1)==1)&(below[:,axis]|above[:,axis])&(dist>=.006)&(dist<=.0088)
        offset=sum(2*int(sub[(j+1)%3]*sub[(j+2)%3]) for j in range(axis))
        nface[valid]=(offset+side*sub[a]*sub[b]+xyz[:,b]*sub[a]+xyz[:,a])[valid]
    mask=np.where(edge,0,cert[ci]);states=(mask[:,None]>>np.arange(0,16,2,dtype="u4"))&3
    k=np.arange(8);corner=cell[:,None,:]+((k[:,None]>>np.arange(3))&1)[None,:,:]
    weight=np.prod(np.where(((k[:,None]>>np.arange(3))&1)[None,:,:]>0,q[:,None,:],1-q[:,None,:]),axis=-1)
    dist=np.linalg.norm(origin+spacing*corner-ro[:,None,:],axis=-1)
    active=(states==0)&(weight>0)&(dist>bias)
    new=old.copy();selected=nface>=0
    ns=narrow[nface[selected],:,1];new[selected]=np.where(ns==0xffffffff,old[selected],ns)
    finite=active&(old!=0xffffffff)
    newempty=active&(new==0)
    oldentries=int(old[finite].sum(dtype="u8"));newentries=int(new[finite].sum(dtype="u8"))
    eligible=finite&bounded[:,None]&(old>=16)
    rayids=ci[:,None]*8+k[None,:]
    hist=np.bincount(rayids[eligible],minlength=tab.size//2)
    ranking=np.argsort(-hist*tab[...,1].reshape(-1).astype("i8"),kind="stable")
    heavy=[{"ray":int(i),"visits":int(hist[i]),"leaves":int(tab.reshape(-1,2)[i,1])} for i in ranking[:2048] if hist[i]>0]
    fine=None
    if refinement:
        t=np.fromfile(refinement,"<u4")
        from bvg_gi_contact_chart_audit import fnv
        if t[0]!=0x42465231 or t[1]!=len(t) or t[2]!=tab.size//2 or list(t[4:6])!=fnv(f):raise ValueError("refinement provenance")
        mapping=t[8:8+int(t[2])]
        entries=t[8+int(t[2]):8+int(t[2])+16*int(t[3])].reshape(-1,8,2)
        octant=np.minimum((np.clip(q*8-np.minimum((q*8).astype(int),7),0,1)*2).astype(int),1)
        child=octant@np.array([1,2,4])
        ids=mapping[rayids]
        eligible=finite&(ids>0)
        refined=old.copy()
        refined[eligible]=entries[ids[eligible]-1,np.broadcast_to(child[:,None],old.shape)[eligible],1]
        newcount=int(refined[finite].sum(dtype="u8"))
        fine={"selected_segments":int(eligible.sum()),"old_leaf_upper_bound":oldentries,"new_leaf_upper_bound":newcount,"reduction_pct":100*(oldentries-newcount)/max(oldentries,1),"refinement_sha256":digest(refinement)}
    return {"fine":fine,"heavy_rays":heavy,"scope":__doc__.strip(),"resolution":resolution,"fallback_receivers":int(select.sum()),"edge_receivers":int(edge.sum()),"narrow_shell_receivers":int(selected.sum()),"active_unknown_segments":int(active.sum()),"unknown_full_bvh_segments":int((active&~(old!=0xffffffff)).sum()),"empty_original_segments":int((active&(old==0)).sum()),"empty_after_shell_segments":int(newempty.sum()),"old_cached_leaf_candidate_upper_bound":oldentries,"new_cached_leaf_candidate_upper_bound":newentries,"leaf_candidate_reduction_pct":100*(oldentries-newentries)/max(oldentries,1),"field_sha256":digest(source),"shell_sha256":digest(packed)}

def compare(reference,candidate,original,resolution,mode="shell"):
    ref,cap,orig=map(Path,(reference,candidate,original));w,h=(1280,720) if resolution=="720p" else (1920,1080)
    a=np.fromfile(ref/"camera.raw","<f4").reshape(48,4);b=np.fromfile(cap/"camera.raw","<f4").reshape(48,4)
    if a[46,0]!=3 or b[46,0]!=1:raise ValueError("toggle mode")
    a[46,0]=1
    if not np.array_equal(a,b) or not np.array_equal(b,np.fromfile(orig/"camera.raw","<f4").reshape(48,4)):raise ValueError("camera")
    r=json.loads((ref.parent/"run.json").read_text());q=json.loads((cap.parent/"run.json").read_text())
    flag="--bvg-sentinel-cache" if mode=="sentinel" else f"--bvg-fallback-{mode}"
    if r["input_sha256"]!=q["input_sha256"] or flag+"-reference" not in r["command"] or flag+"-on" not in q["command"]:raise ValueError("same-binary provenance")
    fields=tuple(f for f in FILES if f!="camera.raw")
    matched={f:digest(ref/f)==digest(cap/f)==digest(orig/f) for f in fields}
    if not all(matched.values()):raise ValueError("input mismatch "+str(matched))
    outputs=("plane3.raw","plane4.raw","display.raw","glass_hdr.raw")
    hashes={f:{"same_binary_exact":digest(ref/f)==digest(cap/f),"original_exact":digest(orig/f)==digest(cap/f)} for f in outputs}
    x=np.fromfile(ref/"plane3.raw","<f4").reshape(h,w,4);y=np.fromfile(cap/"plane3.raw","<f4").reshape(h,w,4)
    if not np.array_equal(x[...,3],y[...,3]):raise ValueError("depth")
    delta=np.max(abs(x[...,:3]-y[...,:3]),axis=-1)
    return {"resolution":resolution,"matched_inputs":matched,"outputs":hashes,"changed_hdr_pixels":int((delta>0).sum()),"max_absolute_hdr_error":float(delta.max()),"reference_timing":timing(ref),"candidate_timing":timing(cap),"passed":all(v["same_binary_exact"] and v["original_exact"] for v in hashes.values())}

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);sub=p.add_subparsers(dest="cmd",required=True)
    s=sub.add_parser("workload")
    for k in ("capture","source","packed","charts","rect","tri"):s.add_argument(k,type=Path)
    s.add_argument("--refinement",type=Path)
    s=sub.add_parser("compare")
    for k in ("reference","candidate","original"):s.add_argument(k,type=Path)
    s.add_argument("--mode",choices=("shell","fine","sentinel"),default="shell")
    for s in sub.choices.values():s.add_argument("--resolution",choices=("720p","1080p"),required=True);s.add_argument("--output",type=Path,required=True)
    a=p.parse_args()
    r=workload(a.capture,a.source,a.packed,a.charts,a.rect,a.tri,a.resolution,a.refinement) if a.cmd=="workload" else compare(a.reference,a.candidate,a.original,a.resolution,a.mode)
    with a.output.open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    print(json.dumps(r,indent=2),flush=True)
    raise SystemExit(0 if r.get("passed",True) else 1)
