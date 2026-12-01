from pathlib import Path
import numpy as np
p=Path(__file__).resolve().parents[1]/"artifacts/project-horizon/analysis/v85_gi_floor"
for api in ("vulkan","d3d12"):
    raw=np.fromfile(p/(api+"_floor.bin"),dtype="<u4").reshape(-1,24)
    assert len(raw)==16384 and (raw[:,3]==0).all() and (raw[:,11]<=8).all()
    v=raw.view("<f4");valid=v[:,7]>0
    energy=np.where(valid[:,None],v[:,:3]+v[:,4:7],0.).astype("<f4")
    assert np.isfinite(energy).all() and (energy>=0).all()
    cache=np.zeros((len(raw),4),dtype="<u4");cache[:,:3]=energy.view("<u4");cache[:,3]=np.where(valid,256|raw[:,11],0)
    cache.tofile(p/(api+"_floor.cache"))
    print(api,"valid",valid.sum(),"payload",cache.nbytes)
a=np.fromfile(p/"vulkan_floor.cache",dtype="<u4").reshape(-1,4);b=np.fromfile(p/"d3d12_floor.cache",dtype="<u4").reshape(-1,4)
print("flags exact",np.array_equal(a[:,3],b[:,3]),"max RGB error",np.abs(a[:,:3].view("<f4")-b[:,:3].view("<f4")).max())
