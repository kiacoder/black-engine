"""Independent FP64 ray intersection comparison for narrow-shell cache.
Samples the padded tangential domain and shell endpoints, including corners.
This is sampling evidence, not a proof of all FP32 boundary cases.
"""
import argparse,json
from pathlib import Path
import numpy as np
from pack_bvg_boundary_gi import read_field,face_cells

def hit(tri,ids,o,d):
    if not len(ids):return False
    t=tri[ids];e=t[:,1]-t[:,0];h=t[:,2]-t[:,0]
    v=np.cross(d,h);det=np.sum(e*v,axis=1)
    valid=abs(det)>1e-7*np.sqrt(np.sum(e*e,1)*np.sum(h*h,1)*np.dot(d,d))
    inv=np.divide(1.,det,out=np.zeros_like(det),where=valid)
    s=o-t[:,0];u=np.sum(s*v,1)*inv;q=np.cross(s,e);w=(q@d)*inv;dist=np.sum(h*q,1)*inv
    return bool(np.any(valid&(u>=-8e-6)&(u<=1+8e-6)&(w>=-8e-6)&(u+w<=1+8e-6)&(dist>=0)&(dist<1)))
def verify(source,packed,samples):
    f,nodes,dims,sub,origin,spacing,table,idx,tri=read_field(source)
    g=np.fromfile(packed,"<u4")
    assert np.array_equal(f,g[:len(f)])
    rows=face_cells(sub);base=len(f);assert g[base]==0x42475631
    tab=g[base+4:base+4+len(rows)*16].reshape(-1,2);data=g[base+4+len(rows)*16:]
    rng=np.random.default_rng(20261202)
    cases=np.flatnonzero(tab[:,1]!=0xffffffff)
    blocked=bad=0;worst=[]
    for j,i in enumerate(rng.choice(cases,samples,replace=True)):
        k=int(i%8);axis,side,*xyz=rows[i//8];xyz=np.array(xyz)
        c=int((xyz[2]*sub[1]+xyz[1])*sub[0]+xyz[0])*8+k
        old=table[c];new=tab[i]
        leaves=idx[int(old[0]):int(old[0])+int(old[1])]
        selected=data[int(new[0]):int(new[0])+int(new[1])]
        assert np.isin(selected,leaves).all()
        def tris(ls):
            return np.concatenate([np.arange(nodes[l,3],nodes[l,3]+nodes[l,7],dtype="i8") for l in ls]) if len(ls) else np.empty(0,dtype="i8")
        lo=origin+spacing*xyz/8-.003;hi=origin+spacing*(xyz+1)/8+.003
        o=lo+(hi-lo)*(rng.integers(0,2,3) if j%4==0 else rng.random(3))
        edge=origin[axis]+side*spacing[axis]*(dims[axis]-1)
        o[axis]=edge+(1 if side else -1)*(.006+.0028*(j%2 if j%4==0 else rng.random()))
        q=origin+spacing*(xyz//8+np.array([(k>>a)&1 for a in range(3)]));d=q-o
        a=hit(tri,tris(leaves),o,d);b=hit(tri,tris(selected),o,d)
        blocked+=a
        if a!=b:
            bad+=1
            if len(worst)<5:worst.append({"entry":int(i),"origin":o.tolist(),"probe":q.tolist(),"reference":a,"candidate":b})
    return {"samples":samples,"blocked":blocked,"mismatches":bad,"worst":worst,"passed":bad==0}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("source",type=Path);p.add_argument("packed",type=Path);p.add_argument("--samples",type=int,default=40000);p.add_argument("--output",type=Path,required=True);a=p.parse_args()
    r=verify(a.source,a.packed,a.samples);a.output.write_text(json.dumps(r,indent=2));print(r);raise SystemExit(0 if r["passed"] else 1)
