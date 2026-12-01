"""Combine room/furniture receiver sets only if all transport inputs agree."""
from pathlib import Path
import numpy as np
root=Path(__file__).resolve().parents[1]/"artifacts/project-horizon/analysis"
p=root/"v90_gi_coherent";p.mkdir(exist_ok=True)
def load(path):
    a=np.fromfile(path,dtype="<u4");magic,n,k,q=map(int,a[:4]);assert magic==0x47495331 and len(a)==4+n+k+q
    return a[4:4+n],a[4+n:4+n+k],a[4+n+k:]
s,t,q=load(root/"v86_gi_room/room.gip");s2,t2,q2=load(root/"v87_gi_furniture/furniture.gip")
assert np.array_equal(s,s2) and np.array_equal(t,t2) and np.array_equal(q[1:16],q2[1:16])
h=q[:16].copy();h[0]=int(q[0])+int(q2[0]);assert h[0]==112640
queries=np.concatenate((h,q[16:],q2[16:]))
np.concatenate((np.array([0x47495331,len(s),len(t),len(queries)],dtype="<u4"),s,t,queries)).tofile(p/"combined.gip")
for api in ("vulkan","d3d12"):
    inputs=root/"v88_gi_gpu_pack_verified"
    a=np.fromfile(inputs/(api+"_room.bin"),dtype="<u4");b=np.fromfile(inputs/(api+"_furniture.bin"),dtype="<u4")
    assert a.size==65536*24 and b.size==47104*24
    np.concatenate((a,b)).tofile(p/(api+"_reference.bin"))
print("One immutable transport snapshot, 630 lobes, 112640 receivers")
