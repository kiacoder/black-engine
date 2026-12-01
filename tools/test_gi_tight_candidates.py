"""Independent sampled triangle-hit oracle for tight GI leaf caches.

Checks every intersected leaf against the cached set, including boundary
receivers and normal-bias expansion. This is a sampled CPU check, not a
proof of GPU floating-point equivalence.
"""
import argparse,json
from pathlib import Path
import numpy as np
from numba import njit

@njit
def slab(o,d,lo,hi):
    a=0.;b=1.
    for j in range(3):
        if d[j]==0:
            if o[j]<lo[j] or o[j]>hi[j]:return False
        else:
            x=(lo[j]-o[j])/d[j];y=(hi[j]-o[j])/d[j]
            a=max(a,min(x,y));b=min(b,max(x,y))
            if a>b:return False
    return True

@njit
def tri_hit(t,o,q):
    d=q-o;length=np.sqrt(np.dot(d,d))
    if length==0:return False
    d=d/length
    a=t[:3];e1=t[4:7]-a;e2=t[8:11]-a
    v=np.cross(d,e2);det=np.dot(e1,v)
    if abs(det)<=1.e-7*np.sqrt(np.dot(e1,e1)*np.dot(e2,e2)*np.dot(d,d)):return False
    s=o-a;u=np.dot(s,v)/det
    if u< -8.e-6 or u>1+8.e-6:return False
    cross=np.cross(s,e1);w=np.dot(d,cross)/det
    if w< -8.e-6 or u+w>1+8.e-6:return False
    dist=np.dot(e2,cross)/det
    return 0<=dist<length

@njit
def check(nodes,nf,triangles,o,q,ids):
    node=0;hits=0
    while node<len(nodes):
        if not slab(o,q-o,nf[node,:3],nf[node,4:7]):
            node=nodes[node,8];continue
        if nodes[node,7]==0:
            node+=1;continue
        blocked=False
        for j in range(nodes[node,7]):
            if tri_hit(triangles[nodes[node,3]+j],o,q):
                blocked=True;break
        if not blocked:
            node=nodes[node,8];continue
        hits+=1
        found=False
        for v in ids:
            if v==node:found=True;break
        if not found:return False,hits
        node=nodes[node,8]
    return True,hits

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("field",type=Path);parser.add_argument("output",type=Path)
    args=parser.parse_args()
    f=np.fromfile(args.field,dtype="<u4");assert f[0]==0x47495738 and f[1]==len(f)
    b=f[16:16+int(f[3])];nodes=b[4:int(b[2])].reshape(-1,12)
    triangles=b[int(b[2]):].reshape(-1,12).view("<f4").astype(np.float64)
    dims=np.array([(int(f[15])>>(8*i))&255 for i in range(3)])
    origin=f[8:11].view("<f4").astype(float);spacing=f[12:15].view("<f4").astype(float)
    bias=float(f[11:12].view("<f4")[0]);sub=(dims-1)*8;n=int(np.prod(sub))*8
    start=int(f[4])+96*int(f[5])+n//8;table=f[start:start+2*n].reshape(-1,2);data=f[start+2*n:]
    valid=np.flatnonzero(table[:,1]!=0xffffffff);rng=np.random.default_rng(42)
    samples=rng.choice(valid,40000,replace=True);total=boundary=0
    for i in samples:
        k=int(i%8);c=int(i//8);xyz=np.array([c%sub[0],(c//sub[0])%sub[1],c//(sub[0]*sub[1])])
        lo=origin+spacing*xyz/8;hi=origin+spacing*(xyz+1)/8
        edge=(xyz==0)|(xyz==sub-1);boundary+=int(edge.any())
        lo-=.03*(xyz==0);hi+=.03*(xyz==sub-1)
        q=origin+spacing*(xyz//8+np.array([(k>>j)&1 for j in range(3)]))
        o=rng.uniform(lo,hi);normal=rng.normal(size=3);o+=bias*normal/np.linalg.norm(normal)
        off,count=map(int,table[i])
        ok,hits=check(nodes,nodes.view("<f4"),triangles,o,q,data[off:off+count])
        assert ok,(i,o,q);total+=hits
    report=dict(sampled_rays=len(samples),boundary_rays=boundary,blocking_leaves=total,missing_leaves=0)
    with args.output.open("x") as stream:json.dump(report,stream,indent=2)
    print(report)
if __name__=="__main__":main()
