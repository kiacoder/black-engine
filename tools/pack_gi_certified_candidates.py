"""Promote empty conservative leaf lists to clear certificates and merge reflection lanes."""
import argparse,json
from pathlib import Path
import numpy as np
def pack(base,cached,reflections,certify):
    a=np.fromfile(cached,dtype="<u4");b=np.fromfile(base,dtype="<u4")
    assert a[0]==0x47495738 and b[0]==0x47495735 and np.array_equal(a[2:len(b)],b[2:])
    dims=np.array([(int(a[15])>>(8*i))&255 for i in range(3)])
    n=int(np.prod((dims-1)*8));start=int(a[4])+96*int(a[5])
    mask=a[start:start+n];table=a[start+n:start+17*n].reshape(-1,8,2)
    shifts=np.arange(0,16,2,dtype=np.uint32)
    states=(mask[:,None]>>shifts)&3
    empty=table[:,:,1]==0
    assert not np.any((states==2)&empty)
    promoted=(states==0)&empty
    if certify:mask[:]|=np.sum(promoted.astype(np.uint32)<<shifts,axis=1,dtype=np.uint32)
    if reflections:
        c=np.fromfile(reflections,dtype="<u4")
        assert c[0]==0x47495737 and len(c)==len(b)
        g=a[16:16+int(a[3])];cg=c[16:16+int(c[3])]
        t=g[int(g[2]):].reshape(-1,12);ct=cg[int(cg[2]):].reshape(-1,12)
        assert np.array_equal(g[:int(g[2])],cg[:int(cg[2])])
        cols=[0,1,2,3,4,5,6,8,9,10]
        assert np.array_equal(t[:,cols],ct[:,cols])
        assert np.array_equal(c[int(c[4]):],b[int(b[4]):])
        t[:,7]=ct[:,7];t[:,11]=ct[:,11];a[0]=0x47495739
    return a,dict(promoted=int(promoted.sum()) if certify else 0,fully_certified_before=int(np.all(states!=0,axis=1).sum()),fully_certified_after=int(np.all((states!=0)|empty,axis=1).sum()) if certify else int(np.all(states!=0,axis=1).sum()),bytes=a.nbytes)
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("base",type=Path);p.add_argument("cached",type=Path);p.add_argument("output",type=Path)
    p.add_argument("--reflections",type=Path);p.add_argument("--certify",action="store_true")
    x=p.parse_args();a,report=pack(x.base,x.cached,x.reflections,x.certify)
    x.output.parent.mkdir(parents=True,exist_ok=True)
    with x.output.open("xb") as f:a.tofile(f)
    x.output.with_suffix(".json").write_text(json.dumps(report,indent=2));print(report)
if __name__=="__main__":main()
