"""Audit conservative quarter-meter spatial broad phase against exhaustive patch search."""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_oriented_chart_audit import lookup,FILES
from visual_guardian_report import digest

def grid(table):
    lo,hi=table[8:14].view("<f4").astype("f8").reshape(2,3)
    if np.any(abs(np.r_[lo,hi])>1000):raise ValueError("grid domain")
    origin=np.floor(lo*4).astype(int)-1;dims=np.floor(hi*4).astype(int)-origin+2
    if np.any(dims<1) or np.any(dims>128) or np.prod(dims)>65536:raise ValueError("grid budget")
    masks=np.zeros(tuple(dims[::-1])+(2,),dtype="<u4")
    for i in range(int(table[2])):
        q=16+16*i;o,u,v,n=table[q:q+12].view("<f4").astype("f8").reshape(4,3)
        pad=.01+.0001*(abs(u).sum()+abs(v).sum())
        a=np.maximum(0,np.floor((o+np.minimum(u,0)+np.minimum(v,0)-pad)*4).astype(int)-origin)
        b=np.minimum(dims-1,np.floor((o+np.maximum(u,0)+np.maximum(v,0)+pad)*4).astype(int)-origin)
        masks[a[2]:b[2]+1,a[1]:b[1]+1,a[0]:b[0]+1,i//32]|=np.uint32(1<<(i%32))
    return origin,dims,masks

def evaluate(base,candidate,field,resolution):
    base,candidate=Path(base),Path(candidate);w,h=(1280,720) if resolution=="720p" else (1920,1080)
    files=FILES+("plane3.raw","plane4.raw","display.raw","glass_hdr.raw")
    matched={f:digest(base/f)==digest(candidate/f) for f in files}
    if not all(matched.values()):raise ValueError("nonidentical native buffers: "+str([k for k,v in matched.items() if not v]))
    t=np.fromfile(field,"<u4");origin,dims,masks=grid(t)
    def read(f,dt,ch):return np.fromfile(base/f,dt).reshape(h,w,ch)
    c=np.fromfile(base/"camera.raw","<f4").astype("f8").reshape(48,4)
    d=read("plane2.raw","<f4",1)[...,0];depth=read("plane3.raw","<f4",4)[...,3]
    normal=read("plane1.raw","<f2",4)[...,:3].astype("f8");normal/=np.maximum(np.linalg.norm(normal,axis=-1,keepdims=True),1e-30)
    sl=read("raster_plane.raw","<f2",4).astype("f8")
    y,x=np.mgrid[:h,:w];ray=c[3,:3]+((x+.5)*c[4,2]*2-1)[...,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[...,None]*c[2,:3]
    pos=c[0,:3]+depth[...,None]*ray
    dd=-depth[...,None]*sl[...,:2]/1024/(d-c[4,0])[...,None]
    dx=ray*dd[...,0,None]+2*c[4,2]*c[1,:3]*depth[...,None];dy=ray*dd[...,1,None]+2*c[4,3]*c[2,:3]*depth[...,None]
    gn=np.cross(dx,dy);gn/=np.maximum(np.linalg.norm(gn,axis=-1,keepdims=True),1e-30);gn[(gn*normal).sum(-1)<0]*=-1
    gn[(sl[...,3]<.5)|(d>=1)]=0
    match,_=lookup(t,pos,gn,normal)
    lo,hi=t[8:14].view("<f4").reshape(2,3)
    broad=((pos>=lo-.0002)&(pos<=hi+.0002)).all(-1)&(d<1)&(np.sum(gn*gn,axis=-1)>.5)
    points=pos[broad];cell=np.floor(points*4).astype(int)-origin
    if not len(cell) or np.any(cell<0) or np.any(cell>=dims):raise ValueError("invalid broad phase")
    bits=masks[cell[:,2],cell[:,1],cell[:,0]]
    cnt=np.array([int(a).bit_count()+int(b).bit_count() for a,b in bits])
    chosen=match[broad];sel=chosen>=0
    included=(bits[np.flatnonzero(sel),chosen[sel]//32]>>(chosen[sel]%32))&1
    if np.any(included!=1) or np.any((match>=0)&~broad):raise ValueError("grid lost selected receiver")
    return {"scope":__doc__.strip(),"resolution":resolution,"grid_dimensions":dims.tolist(),"grid_bytes":int(masks.nbytes+32),"broad_phase_pixels":len(cell),"linear_patch_checks":int(len(cell)*t[2]),"grid_patch_checks":int(cnt.sum()),"mean_grid_candidates":float(cnt.mean()),"max_grid_candidates":int(cnt.max()),"empty_grid_pixels":int((cnt==0).sum()),"selected_receivers":int(sel.sum()),"lost_receivers":0,"matched_buffers":matched,"field_sha256":digest(field),"passed":True}

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("base");p.add_argument("candidate");p.add_argument("field");p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--output",required=True)
    a=p.parse_args();r=evaluate(a.base,a.candidate,a.field,a.resolution)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2)
    print(json.dumps(r,indent=2))
