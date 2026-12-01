"""Pack actual native coarse/refined samples; compare against held-out dense oracle."""
from pathlib import Path
import numpy as np,json
from PIL import Image,ImageDraw
root=Path(__file__).resolve().parents[1]/"artifacts/project-horizon/analysis"
p=root/"v84_gi_adaptive";old=root/"v83_gi_surface"
indices=np.fromfile(p/"indices.bin",dtype="<u4");mapping=np.fromfile(p/"mapping.bin",dtype="<u4")
assert len(mapping)==16384 and len(np.unique(indices))==len(indices) and np.array_equal(mapping[indices],np.arange(len(indices)))
rows={}
def compact(raw):
    v=raw.view("<f4");valid=(raw[:,3]==0)&(v[:,7]>0)
    energy=np.where(valid[:,None],v[:,:3]+v[:,4:7],0.).astype("<f4")
    assert np.isfinite(energy).all() and (energy>=0).all() and (raw[:,3]==0).all() and (raw[:,11]<=8).all()
    result=np.zeros((len(raw),4),dtype="<u4")
    result[:,:3]=energy.view("<u4");result[:,3]=np.where(valid,raw[:,11]|256,0)
    return result
def display(x):
    x=x/np.pi
    return np.floor(255*np.power(x/(1+x),1/2.2)+.5).astype(np.uint8)
for api in ("vulkan","d3d12"):
    coarse=np.fromfile(old/(api+".bin"),dtype="<u4").reshape(-1,24)
    fine=np.fromfile(p/(api+"_refined.bin"),dtype="<u4").reshape(-1,24)
    dense=np.fromfile(old/(api+"_dense.bin"),dtype="<u4").reshape(-1,24)
    assert len(coarse)==4096 and len(fine)==len(indices) and len(dense)==16384
    assert np.array_equal(fine[:,:16],dense[indices,:16]),"refined exact query mismatch"
    c=compact(coarse);f=compact(fine)
    words=np.concatenate((c.ravel(),f.ravel(),mapping))
    np.concatenate((np.array([0x47494131,len(indices),len(words)],dtype="<u4"),words)).tofile(p/(api+".cache"))
    e=c[:,:3].view("<f4").reshape(64,64,3);m=c[:,3].reshape(64,64)
    y,x=np.indices((128,128));u=np.clip((x+.5)*.5-.5,0,63);w=np.clip((y+.5)*.5-.5,0,63)
    ix=u.astype(int);iy=w.astype(int);jx=np.minimum(ix+1,63);jy=np.minimum(iy+1,63);fx=u-ix;fy=w-iy
    nn=e[np.where(fy<.5,iy,jy),np.where(fx<.5,ix,jx)]
    corners=[(iy,ix),(iy,jx),(jy,ix),(jy,jx)]
    flags=[m[i,j] for i,j in corners];ok=np.logical_and.reduce([(a!=0)&(a==flags[0]) for a in flags])
    c0,c1,c2,c3=[e[i,j] for i,j in corners];mix=lambda a,b,t:a*(1-t[:,:,None])+b*t[:,:,None]
    est=np.where(ok[:,:,None],mix(mix(c0,c1,fx),mix(c2,c3,fx),fy),nn).reshape(-1,3)
    est[indices]=f[:,:3].view("<f4")
    result=display(est).reshape(128,128,3)
    truth=np.asarray(Image.open(old/(api+"_dense.ppm")),dtype=np.int16)
    diff=np.abs(result.astype(np.int16)-truth)
    rows[api]=dict(refined=len(indices),total_samples=4096+len(indices),payload_bytes=words.nbytes,mae=float(diff.mean()),max=int(diff.max()),changed=int(np.count_nonzero(np.any(diff,axis=2))),over2=int(np.count_nonzero(np.any(diff>2,axis=2))),dark_to_light=int(np.count_nonzero((truth.max(axis=2)==0)&(result.max(axis=2)>0))),light_to_dark=int(np.count_nonzero((truth.max(axis=2)>0)&(result.max(axis=2)==0))))
    Image.fromarray(result).save(p/(api+"_oracle.png"))
print(json.dumps(rows,indent=2));(p/"packing_metrics.json").write_text(json.dumps(rows,indent=2))
