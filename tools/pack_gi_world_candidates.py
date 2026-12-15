"""Static conservative receiver-cell candidate lists, with exact BVH fallback.

For every t in [0,1], the swept box interpolates its lower and upper
corners toward the probe. Intersect six linear inequalities with [0,1]
to reject BVH boxes outside that volume. Include the normal bias, grid
boundary margin and numeric padding. Leaf triangles retain preorder.
"""
import argparse,json,time
from pathlib import Path
import numpy as np
from numba import njit,prange

CAP=64
FALLBACK=np.uint32(0xffffffff)

@njit
def intersects(lo,hi,qlo,qhi,bmin,bmax):
    a=0.;b=1.
    for j in range(3):
        pad=.005+1.e-4*max(1.,abs(bmin[j]),abs(bmax[j]),bmax[j]-bmin[j])
        # lo+t*(q-lo) <= bmax+pad; hi+t*(q-hi) >= bmin-pad.
        for k in range(2):
            if k==0:
                slope=qlo[j]-lo[j];rhs=bmax[j]+pad-lo[j]
            else:
                slope=hi[j]-qhi[j];rhs=hi[j]-bmin[j]+pad
            if slope>0:b=min(b,rhs/slope)
            elif slope<0:a=max(a,rhs/slope)
            elif rhs<0:return False
            if a>b:return False
    return True

@njit(parallel=True)
def build(nodes,nf,origin,spacing,dims,bias,cap,tri_lo,tri_hi,tight,support=0.):
    sub=(dims-1)*8
    n=sub[0]*sub[1]*sub[2]*8
    counts=np.zeros(n,np.uint32);lists=np.zeros((n,cap),np.uint32)
    for i in prange(n):
        k=i%8;c=i//8
        xyz=np.array([c%sub[0],(c//sub[0])%sub[1],c//(sub[0]*sub[1])])
        lo=np.empty(3,np.float64);hi=lo.copy();q=lo.copy()
        for j in range(3):
            l=origin[j]+spacing[j]*xyz[j]/8.
            h=origin[j]+spacing[j]*(xyz[j]+1)/8.
            q[j]=origin[j]+spacing[j]*(xyz[j]//8+((k>>j)&1))
            pad=bias+.005+1.e-5*max(1.,abs(l),abs(h),abs(q[j]))
            lo[j]=l-pad-(.03 if xyz[j]==0 else 0.)
            hi[j]=h+pad+(.03 if xyz[j]==sub[j]-1 else 0.)
        qlo=np.maximum(origin,q-support);qhi=np.minimum(origin+spacing*(dims-1),q+support)
        node=0;count=0
        while node<len(nodes):
            escape=nodes[node,8]
            if not intersects(lo,hi,qlo,qhi,nf[node,:3],nf[node,4:7]):
                node=escape;continue
            c=nodes[node,7]
            if c==0:
                node+=1;continue
            if tight:
                possible=False
                for j in range(c):
                    tri=nodes[node,3]+j
                    if intersects(lo,hi,qlo,qhi,tri_lo[tri],tri_hi[tri]):
                        possible=True;break
                if not possible:
                    node=escape;continue
            if count==cap:
                counts[i]=FALLBACK;break
            lists[i,count]=node;count+=1
            node=escape
        else:counts[i]=count
    return counts,lists

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("field",type=Path);parser.add_argument("output",type=Path)
    parser.add_argument("--cap",type=int,choices=(64,128,256),default=64)
    parser.add_argument("--triangle-bounds",action="store_true")
    parser.add_argument("--support",type=float,choices=(0.,.18),default=0.,help="expanded endpoint half extent in metres")
    args=parser.parse_args()
    f=np.fromfile(args.field,dtype="<u4");assert f[0]==0x47495735 and f[1]==len(f)
    b=f[16:16+int(f[3])];nodes=b[4:int(b[2])].reshape(-1,12)
    dims=np.array([(int(f[15])>>(8*i))&255 for i in range(3)],dtype=np.int64)
    origin=f[8:11].view("<f4").astype(np.float64);spacing=f[12:15].view("<f4").astype(np.float64)
    bias=float(f[11:12].view("<f4")[0]);mask=f[int(f[4])+96*int(f[5]):]
    assert len(mask)*8==np.prod((dims-1)*8)*8
    start=time.monotonic()
    triangles=b[int(b[2]):].reshape(-1,12).view("<f4")[:,[0,1,2,4,5,6,8,9,10]].reshape(-1,3,3).astype(np.float64)
    tri_lo=triangles.min(1);tri_hi=triangles.max(1)
    counts,lists=build(nodes,nodes.view("<f4"),origin,spacing,dims,bias,args.cap,tri_lo,tri_hi,args.triangle_bounds,args.support)
    valid=counts!=FALLBACK
    states=((mask[:,None]>>np.arange(0,16,2,dtype=np.uint32))&3).reshape(-1)
    report=dict(triangle_bounds=args.triangle_bounds,cap=args.cap,total=len(counts),cached=int(valid.sum()),cached_unknown=int((valid&(states==0)).sum()),unknown=int((states==0).sum()),empty=int((counts==0).sum()),median_candidates=float(np.median(counts[valid])),seconds=time.monotonic()-start)
    table=np.zeros((len(counts),2),dtype="<u4");table[:,1]=counts
    offsets=np.cumsum(np.where(valid,counts,0),dtype=np.uint64)
    table[1:,0]=offsets[:-1];indices=lists[np.arange(args.cap)[None,:]<np.where(valid,counts,0)[:,None]]
    assert len(indices)==offsets[-1] and np.all(indices<b[0]) and np.all(nodes[indices,7]>0)
    if args.support:mask[:]=0 # point certificates do not certify finite endpoint support
    report['support_half_extent_m']=args.support
    out=np.concatenate((f,table.reshape(-1),indices)).astype("<u4")
    out[0]=0x47495738;out[1]=len(out)
    assert len(out)<=21000000
    args.output.parent.mkdir(parents=True,exist_ok=True)
    with args.output.open("xb") as stream:out.tofile(stream)
    report["bytes"]=out.nbytes;report["additional_bytes"]=out.nbytes-f.nbytes
    args.output.with_suffix(".json").write_text(json.dumps(report,indent=2))
    print(report,flush=True)
if __name__=="__main__":main()
