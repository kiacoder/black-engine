"""Independent FP64 segment/triangle oracle for BFR1 fine candidate lists."""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_pack_fallback_refinement import unpack,child_bounds,MAGIC
from bvg_gi_contact_chart_audit import fnv
from visual_guardian_report import digest

def ray_hits(tri,o,q):
    # Independent batched Moller-Trumbore segment test.
    if not len(tri):return np.zeros(len(o),bool)
    d=q-o;length=np.linalg.norm(d,axis=1);d=d/np.maximum(length[:,None],1e-30)
    a=tri[:,0];e=tri[:,1]-a;h=tri[:,2]-a
    p=np.cross(d[:,None,:],h);det=(e*p).sum(-1)
    valid=abs(det)>1e-7*np.linalg.norm(e,axis=1)*np.linalg.norm(h,axis=1)
    inv=np.divide(1.,det,out=np.zeros_like(det),where=valid)
    s=o[:,None,:]-a;u=(s*p).sum(-1)*inv;c=np.cross(s,e)
    v=(c*d[:,None,:]).sum(-1)*inv;t=(h*c).sum(-1)*inv
    return np.any(valid&(u>=-8e-6)&(u<=1+8e-6)&(v>=-8e-6)&(u+v<=1+8e-6)&(t>=0)&(t<length[:,None]),axis=1)

def verify(source,packed):
    f,dims,sub,tab,idx,nodes,tri,origin,spacing,bias=unpack(source)
    t=np.fromfile(packed,"<u4")
    if len(t)<8 or t[0]!=MAGIC or t[1]!=len(t) or t[2]!=len(tab) or list(t[4:6])!=fnv(f):raise ValueError("provenance")
    m=t[8:8+len(tab)];entries=t[8+len(tab):8+len(tab)+16*int(t[3])].reshape(-1,2);data=t[8+len(tab)+16*int(t[3]):]
    selected=np.flatnonzero(m);cursor=0
    if not np.array_equal(m[selected],np.arange(1,len(selected)+1)):raise ValueError("mapping")
    rng=np.random.default_rng(20261203);corners=((np.arange(8)[:,None]>>np.arange(3))&1)
    bad=[];samples=blocked=0
    def triangles(leaves):
        return tri[np.concatenate([np.arange(nodes[l,3],nodes[l,3]+nodes[l,7],dtype="i8") for l in leaves])] if len(leaves) else tri[:0]
    for i,ray in enumerate(selected):
        off,count=map(int,tab[ray]);old=idx[off:off+count];base=triangles(old)
        if np.any(tab[(ray//8)*8:(ray//8+1)*8,1]==0xffffffff):raise ValueError("budget")
        for child in range(8):
            off,count=map(int,entries[i*8+child]);leaves=data[off:off+count]
            if off!=cursor or not np.isin(leaves,old).all() or np.any(leaves[1:]<=leaves[:-1]):raise ValueError("list")
            cursor+=count
            lo,hi,q=child_bounds(int(ray),child,sub,origin,spacing,bias)
            o=lo+(hi-lo)*np.vstack((corners,rng.random((8,3))))
            ref=ray_hits(base,o,q);new=ray_hits(triangles(leaves),o,q)
            samples+=len(o);blocked+=int(ref.sum())
            if not np.array_equal(ref,new):bad.append({"ray":int(ray),"child":child,"mismatches":int((ref!=new).sum())})
    if cursor!=len(data):raise ValueError("payload")
    return {"scope":__doc__.strip(),"sampled_segments":samples,"blocked_segments":blocked,"selected_rays":len(selected),"mismatches":sum(q["mismatches"] for q in bad),"worst":bad[:10],"source_sha256":digest(source),"refinement_sha256":digest(packed),"passed":not bad}
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("source");p.add_argument("packed");p.add_argument("--output",type=Path,required=True);a=p.parse_args()
    r=verify(a.source,a.packed)
    with a.output.open("x",encoding="utf-8") as file:json.dump(r,file,indent=2)
    print(r,flush=True);raise SystemExit(0 if r["passed"] else 1)
