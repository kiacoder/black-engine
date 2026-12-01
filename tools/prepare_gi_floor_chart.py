"""Trusted v80 regional export -> fixed floor chart at the actual mesh's top height."""
from pathlib import Path
import numpy as np
root=Path(__file__).resolve().parents[1]/"artifacts/project-horizon/analysis"
folder=root/"v85_gi_floor";folder.mkdir(exist_ok=False)
src=np.fromfile(root/"v80_gi_scene/scene.gip",dtype="<u4")
magic,n,p,q=map(int,src[:4]);assert magic==0x47495331 and q==16+4096*12
params=src[4+n:4+n+p].copy();query=src[4+n+p:]
assert params[0]==108 and query[3]==18
# Probe positions and receiver positions share the same new y range.
qb=int(params[7]);lobes=params[qb:].reshape(-1,12).view("<f4")
for i in range(len(lobes)):
    y=(i//6//3)%2
    lobes[i,1]=32.78+2.82*y
header=query[:16].copy();header[0]=128**2
hf=header.view("<f4");hf[5]=32.78;hf[9]=2.82
records=np.repeat(query[16:28][None,:],128**2,axis=0);coords=records.view("<f4")
y,x=np.indices((128,128));coords[:,0]=(2+6*(x.ravel()+.5)/128).astype(np.float32);coords[:,1]=np.float32(32.78);coords[:,2]=(-2+6*(y.ravel()+.5)/128).astype(np.float32)
out=np.concatenate((np.array([magic,n,p,16+128**2*12],dtype="<u4"),src[4:4+n],params,header,records.ravel()))
out.tofile(folder/"floor.gip")
print("Floor chart: 16384 receivers, y=32.78m (20mm above top), x=2..8, z=-2..4")
