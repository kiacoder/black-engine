"""Create independent dense reference queries, preserving geometry/probe inputs."""
from pathlib import Path
import numpy as np
root=Path(__file__).resolve().parents[1]/"artifacts/project-horizon/analysis"
folder=root/"v83_gi_surface"
folder.mkdir(exist_ok=False)
src=np.fromfile(root/"v80_gi_scene/scene.gip",dtype="<u4")
magic,n,p,q=map(int,src[:4])
assert magic==0x47495331 and q==16+4096*12 and src.size==4+n+p+q
query=src[4+n+p:]
assert query[0]==4096
header=query[:16].copy();header[0]=128**2
records=np.repeat(query[16:28][None,:],128**2,axis=0)
coords=records.view("<f4")
y,x=np.indices((128,128))
coords[:,0]=(2+6*(x.ravel()+.5)/128).astype(np.float32)
coords[:,2]=(-2+6*(y.ravel()+.5)/128).astype(np.float32)
dst=np.concatenate((np.array([magic,n,p,16+128**2*12],dtype="<u4"),src[4:4+n+p],header,records.ravel()))
dst.tofile(folder/"dense.gip")
print("Dense queries:",header[0],"bytes:",dst.nbytes)
