"""Select dense receiver positions using coarse cache only, never the held-out reference."""
from pathlib import Path
import numpy as np,json
root=Path(__file__).resolve().parents[1]/"artifacts/project-horizon/analysis"
src=np.fromfile(root/"v80_gi_scene/scene.gip",dtype="<u4")
magic,n,p,q=map(int,src[:4]);assert magic==0x47495331 and q==16+4096*12
raw=np.fromfile(root/"v83_gi_surface/vulkan.bin",dtype="<u4").reshape(64,64,24)
v=raw.view("<f4")
energy=np.where(((raw[:,:,3]==0)&(v[:,:,7]>0))[:,:,None],v[:,:,:3]+v[:,:,4:7],0.)
lum=energy/np.pi
rgb=np.floor(255*np.power(lum/(1+lum),1/2.2)+.5)
y,x=np.indices((128,128));u=np.clip((x+.5)*.5-.5,0,63);w=np.clip((y+.5)*.5-.5,0,63)
ix=u.astype(int);iy=w.astype(int);jx=np.minimum(ix+1,63);jy=np.minimum(iy+1,63)
corners=[(iy,ix),(iy,jx),(jy,ix),(jy,jx)]
counts=np.stack([raw[i,j,11] for i,j in corners])
coverage=np.stack([v[i,j,7] for i,j in corners])
colors=np.stack([rgb[i,j] for i,j in corners])
edge=(counts.max(axis=0)!=counts.min(axis=0))|((coverage.max(axis=0)>0)&(coverage.min(axis=0)<=0))
span=np.ptp(colors,axis=0).max(axis=-1)
base=(edge|(span>8))
# Dilate by two fine texels, accounting for unsampled features around known edges.
mask=base.copy()
for dy in range(-2,3):
    for dx in range(-2,3):
        mask|=base[np.clip(y+dy,0,127),np.clip(x+dx,0,127)]
indices=np.flatnonzero(mask.ravel()).astype("<u4")
folder=root/"v84_gi_adaptive";folder.mkdir(exist_ok=False)
query=src[4+n+p:];header=query[:16].copy();header[0]=len(indices)
records=np.repeat(query[16:28][None,:],len(indices),axis=0);coords=records.view("<f4")
coords[:,0]=(2+6*(indices%128+.5)/128).astype(np.float32)
coords[:,2]=(-2+6*(indices//128+.5)/128).astype(np.float32)
dst=np.concatenate((np.array([magic,n,p,16+len(indices)*12],dtype="<u4"),src[4:4+n+p],header,records.ravel()))
dst.tofile(folder/"refined.gip");indices.tofile(folder/"indices.bin")
mapping=np.full(128*128,0xffffffff,dtype="<u4");mapping[indices]=np.arange(len(indices),dtype="<u4")
mapping.tofile(folder/"mapping.bin")
print(json.dumps({"coarse":4096,"refined":len(indices),"total":4096+len(indices),"dense":16384,"selection_fraction":len(indices)/16384}))
