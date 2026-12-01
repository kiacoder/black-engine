"""Compare matched v3/v4 native captures and independently check every covered pixel."""
from pathlib import Path
import numpy as np
import csv,json,statistics,sys
root=Path(sys.argv[1])
reports={}
for res,w,h in [('720p',1280,720),('1080p',1920,1080)]:
    ref=root/f'{res}_reference'; tiled=root/f'{res}_tiled'
    def read(p,i,dtype,n):
        dt=np.dtype(dtype);pitch=((w*n*dt.itemsize+255)//256)*256
        return np.fromfile(p/f'plane{i}.raw',dtype=dt).reshape(h,pitch//dt.itemsize)[:,:w*n].reshape(h,w,n)
    for i,typ,n in [(0,'u1',4),(1,'<f2',4),(2,'<f4',1),(4,'<f4',4)]:
        assert np.array_equal(read(ref,i,typ,n),read(tiled,i,typ,n)),(res,'control mismatch',i)
    r=read(ref,3,'<f4',4);t=read(tiled,3,'<f4',4)
    assert np.isfinite(t).all() and np.array_equal(r[:,:,3],t[:,:,3])
    diff=np.abs(r[:,:,:3]-t[:,:,:3]); rel=diff/np.maximum(np.abs(r[:,:,:3]),.1)
    assert rel.max()<1e-5,(res,float(rel.max()))
    cam=np.fromfile(tiled/'camera.raw','<f4').reshape(-1,4)
    assert (ref/'camera.raw').read_bytes()==(tiled/'camera.raw').read_bytes()
    depth=read(tiled,2,'<f4',1)[:,:,0]; yy,xx=np.nonzero(depth<1)
    d=depth[yy,xx]; dist=cam[4,1]/(d-cam[4,0])
    ray=cam[3,:3]+((xx.astype(np.float32)+.5)*cam[4,2]*2-1)[:,None]*cam[1,:3]+((yy.astype(np.float32)+.5)*cam[4,3]*2-1)[:,None]*cam[2,:3]
    pos=cam[0,:3]+ray*dist[:,None]
    masks=np.fromfile(tiled/'tile_masks.raw','<u4')
    assert masks.size==2048
    pm=masks[(yy//32)*((w+31)//32)+xx//32]
    checks=0
    for i in range(int(cam[5,3])):
        pr=cam[7+2*i]
        inside=np.sum((pos-pr[:3])**2,axis=1)<pr[3]**2
        missed=inside & ((pm & (1<<i))==0)
        assert not missed.any(),(res,i,int(missed.sum()))
        checks+=int(inside.sum())
    rows=list(csv.DictReader((tiled/'tiles.csv').open()))[24:-8]
    a=json.loads((ref/'metrics.json').read_text())['median_ms']
    b=json.loads((tiled/'metrics.json').read_text())['median_ms']
    rep=dict(covered_pixels=len(xx),light_pixel_pairs=checks,missed_light_pixel_pairs=0,
             max_hdr_abs=float(diff.max()),max_hdr_relative=float(rel.max()),
             changed_hdr_pixels=int(np.any(diff!=0,axis=2).sum()),
             tile_candidate_ratio=statistics.mean(int(x['candidate_count'])/max(1,int(x['all_light_count'])) for x in rows),
             median_cpu_tile_build_ms=statistics.median(int(x['build_ns'])/1e6 for x in rows),
             reference_gpu_ms=a,tiled_gpu_ms=b)
    reports[res]=rep
(root/'comparison.json').write_text(json.dumps(reports,indent=2))
print(json.dumps(reports,indent=2))
