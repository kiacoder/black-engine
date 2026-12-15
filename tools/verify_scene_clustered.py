"""Verify matched BDL1 native scene captures, including candidate membership."""
import argparse,csv,json,statistics
from pathlib import Path
import numpy as np
from PIL import Image
p=argparse.ArgumentParser()
p.add_argument("reference",type=Path);p.add_argument("indexed",type=Path)
p.add_argument("--resolution",choices=["720p","1080p"],default="720p")
args=p.parse_args()
a,b=args.reference,args.indexed
w,h=(1280,720) if args.resolution=="720p" else (1920,1080)
def plane(folder,i,dtype,n):
    dt=np.dtype(dtype);pitch=((w*n*dt.itemsize+255)//256)*256
    return np.fromfile(folder/f"plane{i}.raw",dt).reshape(h,pitch//dt.itemsize)[:,:w*n].reshape(h,w,n)
for i,(dt,n) in enumerate([("u1",4),("<u2",4),("<u4",1),("<u4",4),("<u4",4)]):
    x,y=plane(a,i,dt,n),plane(b,i,dt,n)
    assert np.array_equal(x,y),(i,int(np.count_nonzero(x!=y)))
assert (a/"camera.raw").read_bytes()==(b/"camera.raw").read_bytes()
assert (a/"light_records.raw").read_bytes()==(b/"light_records.raw").read_bytes()
records=np.fromfile(b/"light_records.raw","<f4").reshape(-1,2,4)
table=np.fromfile(b/"cluster_words.raw","<u4")
assert table[0]==0x314c4442 and table[1]==0 and table[2]==len(records) and table[9]==len(table)
reference=np.fromfile(a/"cluster_words.raw","<u4")
assert len(reference)==10 and reference[1]==1 and reference[2]==len(records)
nx,ny,nz=map(int,table[3:6]);base,idx=map(int,table[6:8])
edges=table[10:base].view("<f4")
xe,ye,ze=edges[:nx+1],edges[nx+1:nx+ny+2],edges[nx+ny+2:]
offsets=table[base:idx];ids=table[idx:]
assert len(offsets)==nx*ny*nz+1 and offsets[-1]==len(ids)
cam=np.fromfile(b/"camera.raw","<f4").reshape(-1,4)
eye,right,up,forward=cam[:4,:3];proj=cam[4]
hdr=plane(b,3,"<f4",4)
assert np.isfinite(hdr).all() and (hdr[:,:,:3]>=0).all()
yy,xx=np.nonzero(hdr[:,:,3]>0)
ndcx=(xx.astype(np.float32)+np.float32(.5))*proj[2]*2-1
ndcy=(yy.astype(np.float32)+np.float32(.5))*proj[3]*2-1
z=hdr[yy,xx,3]
x=ndcx*np.linalg.norm(right);y=ndcy*np.linalg.norm(up)
valid=(x>=xe[0])&(x<=xe[-1])&(y>=ye[0])&(y<=ye[-1])&(z>=ze[0])&(z<=ze[-1])
xc=np.clip(np.searchsorted(xe,x,side="right")-1,0,nx-1)
yc=np.clip(np.searchsorted(ye,y,side="right")-1,0,ny-1)
zc=np.clip(np.searchsorted(ze,z,side="right")-1,0,nz-1)
cell=(zc*ny+yc)*nx+xc
counts=np.diff(offsets).astype(np.int64)
candidate=int(counts[cell[valid]].sum()+np.count_nonzero(~valid)*len(records))
# Independent sphere membership against reconstructed world positions.
# Group receiver IDs by cell so each light tests only the cells it occupies.
ray=forward[None,:]+ndcx[:,None]*right+ndcy[:,None]*up
pos=eye[None,:]+ray*z[:,None]
pairs=0
for i,rec in enumerate(records):
    if rec[1,3]==0 or not np.any(rec[1,:3]):continue
    delta=pos-rec[0,:3];hit=np.einsum("ij,ij->i",delta,delta)<rec[0,3]**2
    pairs+=int(hit.sum())
    selected=np.zeros(len(counts),bool)
    # Construct exact membership from CSR (ascending original IDs).
    selected[np.searchsorted(offsets,np.flatnonzero(ids==i),side="right")-1]=True
    assert np.all(selected[cell[hit&valid]]),("missing light",i,int(np.count_nonzero(~selected[cell[hit&valid]])))
def timings(folder):
    rows=list(csv.DictReader((folder/"timing.csv").open()))[24:-8]
    cs=list(csv.DictReader((folder/"clusters.csv").open()))[24:-8]
    return {**{k:statistics.median(int(r[k])/1e6 for r in rows) for k in ("geometry_ns","resolve_ns","forward_ns")},
            **{k:statistics.median(int(r[k])/1e6 for r in cs) for k in ("build_ns","create_ns")},
            "mode_counts":sorted(set(int(r["mode"]) for r in cs))}
rgb=hdr[:,:,:3];tone=np.rint(np.clip(rgb*.18/(1+rgb*.18),0,1)**(1/2.2)*255).astype(np.uint8)
Image.fromarray(tone).save(b/"deferred.png")
report={"lights":len(records),"pixels":len(z),"hdr_changed_pixels":0,"true_sphere_pairs":pairs,
        "missed_pairs":0,"candidate_visits":candidate,"all_light_visits":len(z)*len(records),
        "fallback_pixels":int(np.count_nonzero(~valid)),"packed_words":len(table),
        "reference":timings(a),"indexed":timings(b)}
(b/"comparison.json").write_text(json.dumps(report,indent=2))
print(json.dumps(report,indent=2))
