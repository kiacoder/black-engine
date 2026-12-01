"""Pack a matching static GI field with RGB8 triangle shading data.

The two reserved triangle words store diffuse albedo and emission. This
experimental ABI is limited to unit-range radiance and static Vulkan.
"""
import argparse
from pathlib import Path
import numpy as np

def pack(field,snapshot):
    f=np.fromfile(field,dtype="<u4")
    s=np.fromfile(snapshot,dtype="<u4")
    if len(f)<16 or f[0]!=0x47495735 or f[1]!=len(f) or f[2]!=16:
        raise ValueError("compact GIW5 field required")
    if len(s)<4 or s[0]!=0x47495331 or len(s)!=4+sum(int(x) for x in s[1:4]):
        raise ValueError("invalid scene snapshot")
    b=f[16:16+int(f[3])]
    if not np.array_equal(b,s[4:4+int(s[1])]):
        raise ValueError("geometry mismatch")
    p=s[4+int(s[1]):4+int(s[1])+int(s[2])]
    t=b[int(b[2]):].reshape(-1,12)
    m=p[8:int(p[6])].reshape(-1,8).view("<f4")
    if len(t)!=len(m) or not np.array_equal(np.sort(t[:,3]),np.arange(len(t))):
        raise ValueError("triangle material ID mismatch")
    if t[:,7].any() or t[:,11].any():
        raise ValueError("triangle storage lanes are occupied")
    def rgb8(x):
        if not np.isfinite(x).all() or (x<0).any() or (x>1).any():
            raise ValueError("RGB8 experimental field requires finite unit-range colors")
        u=np.round(x*255).astype("<u4")
        return u[:,0]|u[:,1]<<8|u[:,2]<<16
    t[:,7]=rgb8(m[t[:,3],:3])
    t[:,11]=rgb8(m[t[:,3],4:7])
    f[0]=0x47495737
    return f

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("field",type=Path)
    parser.add_argument("snapshot",type=Path)
    parser.add_argument("output",type=Path)
    args=parser.parse_args()
    f=pack(args.field,args.snapshot)
    with args.output.open("xb") as stream:
        f.tofile(stream)
    print("Packed",f.nbytes,"bytes")
if __name__=="__main__":
    main()
