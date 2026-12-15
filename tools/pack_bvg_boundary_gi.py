"""Conservative narrow-shell leaf cache for actual biased GI receiver origins.
The six face shells are outside the probe grid by 6..8.8 mm. Only receivers
inside the proven shell can use these lists; all others keep the original
candidate traversal. Source field bytes are retained verbatim.
"""
import argparse,hashlib,json,time
from pathlib import Path
import numpy as np
from numba import njit,prange

@njit
def swept_intersects(lo,hi,q,bmin,bmax):
    # Expanded triangle bounds account for floating-point ray arithmetic and
    # the original barycentric tolerance. Test every t in [0,1] via intervals.
    a=0.;b=1.
    for j in range(3):
        pad=.00015+1.e-5*max(1.,abs(bmin[j]),abs(bmax[j]),2*(bmax[j]-bmin[j]))
        for k in range(2):
            if k==0:slope=q[j]-lo[j];rhs=bmax[j]+pad-lo[j]
            else:slope=hi[j]-q[j];rhs=hi[j]-bmin[j]+pad
            if slope>0:b=min(b,rhs/slope)
            elif slope<0:a=max(a,rhs/slope)
            elif rhs<0:return False
            if a>b:return False
    return True

def face_cells(sub):
    rows=[]
    for axis in range(3):
        u=(axis+1)%3;v=(axis+2)%3
        for side in range(2):
            for j in range(sub[v]):
                for i in range(sub[u]):
                    xyz=np.zeros(3,dtype=np.int64)
                    xyz[axis]=sub[axis]-1 if side else 0
                    xyz[u]=i;xyz[v]=j
                    rows.append((axis,side,*xyz))
    return np.array(rows,dtype=np.int64)

@njit(parallel=True)
def build(rows,sub,origin,spacing,dims,table,indices,nodes,tri_lo,tri_hi):
    counts=np.zeros(len(rows)*8,np.uint32);lists=np.zeros((len(counts),256),np.uint32)
    for i in prange(len(counts)):
        k=i%8;row=rows[i//8];axis=row[0];side=row[1];xyz=row[2:]
        cell=(xyz[2]*sub[1]+xyz[1])*sub[0]+xyz[0];source=cell*8+k
        old=table[source,1]
        if old==0xffffffff:
            counts[i]=0xffffffff;continue
        lo=np.empty(3,np.float64);hi=lo.copy();q=lo.copy()
        for j in range(3):
            l=origin[j]+spacing[j]*xyz[j]/8.;h=origin[j]+spacing[j]*(xyz[j]+1)/8.
            # Actual biased ray origins can drift outside their un-biased
            # tangential subcell by up to the field bias. Include it.
            lo[j]=l-.003;hi[j]=h+.003
            q[j]=origin[j]+spacing[j]*(xyz[j]//8+((k>>j)&1))
            if j==axis:
                edge=origin[j]+side*spacing[j]*(dims[j]-1)
                lo[j]=edge+(.006 if side else -.0088)-.0001
                hi[j]=edge+(.0088 if side else -.006)+.0001
        count=0
        for leaf in indices[table[source,0]:table[source,0]+old]:
            possible=False
            for j in range(nodes[leaf,7]):
                tri=nodes[leaf,3]+j
                if swept_intersects(lo,hi,q,tri_lo[tri],tri_hi[tri]):
                    possible=True;break
            if possible:
                lists[i,count]=leaf;count+=1
        counts[i]=count
    return counts,lists

def read_field(path):
    f=np.fromfile(path,"<u4")
    if len(f)<16 or f[0]!=0x47495738 or f[1]!=len(f):raise ValueError("expected validated GIW5")
    b=f[16:16+int(f[3])];nodes=b[4:int(b[2])].reshape(-1,12)
    dims=np.array([(int(f[15])>>(8*i))&255 for i in range(3)],dtype=np.int64);sub=(dims-1)*8
    origin=f[8:11].view("<f4").astype("f8");spacing=f[12:15].view("<f4").astype("f8")
    n=int(np.prod(sub));end=int(f[4])+96*int(f[5])+n;start=end+16*n
    table=f[end:start].reshape(-1,2);idx=f[start:]
    tri=b[int(b[2]):].reshape(-1,12).view("<f4")[:,[0,1,2,4,5,6,8,9,10]].reshape(-1,3,3).astype("f8")
    return f,nodes,dims,sub,origin,spacing,table,idx,tri

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("field",type=Path);p.add_argument("output",type=Path);a=p.parse_args()
    t=time.monotonic();f,nodes,dims,sub,origin,spacing,table,idx,tri=read_field(a.field)
    rows=face_cells(sub);counts,lists=build(rows,sub,origin,spacing,dims,table,idx,nodes,tri.min(1),tri.max(1))
    valid=counts!=0xffffffff;lens=np.where(valid,counts,0);tab=np.zeros((len(counts),2),"<u4");tab[:,1]=counts
    offsets=np.cumsum(lens,dtype="u8");tab[1:,0]=offsets[:-1];data=lists[np.arange(256)[None,:]<lens[:,None]]
    header=np.array([0x42475631,4+tab.size+len(data),len(counts),8800],"<u4")
    out=np.concatenate((f,header,tab.ravel(),data)).astype("<u4")
    assert len(out)<=21000000 and len(data)==offsets[-1]
    with a.output.open("xb") as file:out.tofile(file)
    result={"face_cells":len(rows),"rays":len(counts),"clear":int((counts==0).sum()),"fallback":int((~valid).sum()),"leaf_entries":len(data),"bytes":out.nbytes,"seconds":time.monotonic()-t,"source_sha256":hashlib.sha256(a.field.read_bytes()).hexdigest(),"output_sha256":hashlib.sha256(a.output.read_bytes()).hexdigest()}
    a.output.with_suffix(".json").write_text(json.dumps(result,indent=2));print(result,flush=True)
if __name__=="__main__":main()
