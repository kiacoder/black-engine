"""Independent brute-force comparison for packed world BVH nearest hits.
CPU oracle verifies the traversal algorithm and geometry, not GPU precision.
"""
import argparse,json
from pathlib import Path
import numpy as np

def load(path):
    f=np.fromfile(path,dtype="<u4")
    assert f[0]==0x47495737 and f[1]==len(f)
    b=f[16:16+int(f[3])]
    nodes=b[4:int(b[2])].reshape(-1,12)
    triangles=b[int(b[2]):].reshape(-1,12)
    return f,nodes,triangles

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("field",type=Path)
    parser.add_argument("output",type=Path)
    args=parser.parse_args()
    f,nodes,tri=load(args.field)
    xyz=tri.view("<f4")[:,[0,1,2,4,5,6,8,9,10]].reshape(-1,3,3).astype(np.float64)
    a=xyz[:,0];e1=xyz[:,1]-a;e2=xyz[:,2]-a
    lo=nodes.view("<f4")[:,:3].astype(np.float64);hi=nodes.view("<f4")[:,4:7].astype(np.float64)
    def intersection(o,d,inds):
        x=a[inds];u=e1[inds];v=e2[inds]
        h=np.cross(d,v);det=np.sum(u*h,axis=1)
        valid=np.abs(det)>1e-7*np.sqrt(np.sum(u*u,axis=1)*np.sum(v*v,axis=1))
        safe=np.where(valid,det,1.)
        s=o-x;beta=np.sum(s*h,axis=1)/safe;q=np.cross(s,u)
        gamma=(q@d)/safe;t=np.sum(v*q,axis=1)/safe
        valid&=(beta>=-8e-6)&(beta<=1+8e-6)&(gamma>=-8e-6)&(beta+gamma<=1+8e-6)&(t>=.002)&(t<20)
        return np.where(valid,t,np.inf)
    def walk(o,d,budget):
        i=0;nt=tt=0;best=20.;hit=-1
        while i<len(nodes):
            if nt>=budget:return "unknown",best,hit,nt,tt
            nt+=1;c=int(nodes[i,7]);escape=int(nodes[i,8]);mn=.002;mx=best
            for ax in range(3):
                if d[ax]==0:
                    if o[ax]<lo[i,ax] or o[ax]>hi[i,ax]:mn,mx=1,0;break
                else:
                    t0=(lo[i,ax]-o[ax])/d[ax];t1=(hi[i,ax]-o[ax])/d[ax]
                    mn=max(mn,min(t0,t1));mx=min(mx,max(t0,t1))
                    if mn>mx:break
            if mn>mx:i=escape;continue
            if not c:i+=1;continue
            for j in range(c):
                if tt>=budget:return "unknown",best,hit,nt,tt
                tt+=1;k=int(nodes[i,3])+j;t=float(intersection(o,d,[k])[0])
                if t<best:best=t;hit=k
            i=escape
        return ("hit" if hit>=0 else "miss"),best,hit,nt,tt
    def near(o,d,budget):
        def box(i,best):
            mn,mx=.002,best
            for ax in range(3):
                if d[ax]==0:
                    if o[ax]<lo[i,ax] or o[ax]>hi[i,ax]:return np.inf
                    continue
                x=(lo[i,ax]-o[ax])/d[ax];y=(hi[i,ax]-o[ax])/d[ax]
                mn=max(mn,min(x,y));mx=min(mx,max(x,y))
                if mn>mx:return np.inf
            return mn
        best=20.;hit=-1;nt=1;tt=0;stack=[(0,box(0,best))]
        while stack:
            i,entry=stack.pop()
            if entry>best:continue
            c=int(nodes[i,7])
            if not c:
                if nt+2>budget:return "unknown",best,hit,nt,tt
                left=i+1;right=int(nodes[left,8])
                children=[(left,box(left,best)),(right,box(right,best))];nt+=2
                stack.extend(sorted((x for x in children if x[1]<=best),key=lambda x:x[1],reverse=True))
                assert len(stack)<=21
            else:
                for j in range(c):
                    if tt>=budget:return "unknown",best,hit,nt,tt
                    tt+=1;k=int(nodes[i,3])+j;t=float(intersection(o,d,[k])[0])
                    if t<best or (t==best and hit>=0 and k<hit):best=t;hit=k
        return ("hit" if hit>=0 else "miss"),best,hit,nt,tt
    rng=np.random.default_rng(42);origin=f[8:11].view("<f4");spacing=f[12:15].view("<f4");dims=np.array([(int(f[15])>>(8*i))&255 for i in range(3)])
    indices=np.arange(len(tri));counts=dict(hit=0,miss=0,unknown=0);maxerr=0.;visits=[];nearvisits=[];nearc=dict(hit=0,miss=0,unknown=0)
    for i in range(240):
        o=origin+rng.random(3)*spacing*(dims-1)
        d=rng.normal(size=3) if i<216 else np.eye(3)[i%3]*(-1 if i%2 else 1);d/=np.linalg.norm(d)
        exact=intersection(o,d,indices).min()
        state,t,k,nt,tt=walk(o,d,10000000)
        assert state!="unknown"
        assert (state=="miss")==np.isinf(exact),(i,state,exact)
        if state=="hit":
            err=abs(t-exact);maxerr=max(maxerr,err);assert err<1e-8,(i,t,exact)
        bounded,bt,bk,bn,bc=walk(o,d,2048);counts[bounded]+=1
        if bounded!="unknown":assert bounded==state and abs(bt-t)<1e-8
        visits.append(nt)
        ns,nd,nk,nn,ntt=near(o,d,2048)
        nearc[ns]+=1;nearvisits.append(nn)
        assert ns==state and abs(nd-t)<1e-8,(i,ns,state,nd,t)
    report=dict(rays=240,triangles=len(tri),bounded=counts,max_distance_error=maxerr,median_node_visits=float(np.median(visits)),max_node_visits=max(visits),near_first=nearc,near_median_node_visits=float(np.median(nearvisits)),near_max_node_visits=max(nearvisits))
    with args.output.open("x") as stream:json.dump(report,stream,indent=2)
    print(report)
if __name__=="__main__":main()
