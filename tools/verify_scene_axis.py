"""Verify GPU-generated separable cluster masks against native all-light and CPU CSR captures."""
import argparse,csv,json,statistics
from pathlib import Path
import numpy as np
from PIL import Image
p=argparse.ArgumentParser()
p.add_argument("reference",type=Path);p.add_argument("csr",type=Path);p.add_argument("axis",type=Path)
p.add_argument("--resolution",choices=["720p","1080p"],default="720p")
args=p.parse_args()
a,b,c=args.reference,args.csr,args.axis
w,h=(1280,720) if args.resolution=="720p" else (1920,1080)
for name in ["camera.raw","light_records.raw"]+[f"plane{i}.raw" for i in range(5)]:
    ref=(a/name).read_bytes()
    assert ref==(b/name).read_bytes()==(c/name).read_bytes(),name
table=np.fromfile(c/"cluster_words.raw","<u4")
csr=np.fromfile(b/"cluster_words.raw","<u4")
lights,nx,ny,nz,words=map(int,table[1:6]);base=int(table[7])
assert 0<lights<=4096 and words==(lights+31)//32
assert base==11+nx+ny+nz and len(table)==base+(nx+ny+nz)*words
assert list(csr[2:6])==[lights,nx,ny,nz]
edges=table[8:base].view("<f4")
assert np.array_equal(edges,csr[10:int(csr[6])].view("<f4"))
mask=table[base:].reshape(nx+ny+nz,words)
if lights%32:assert not np.any(mask[:,-1]>>np.uint32(lights%32))
offsets=csr[int(csr[6]):int(csr[7])]
ids=csr[int(csr[7]):]
cells=np.repeat(np.arange(nx*ny*nz),np.diff(offsets).astype(np.int64))
x=cells%nx;y=(cells//nx)%ny;z=cells//(nx*ny)
ww=ids//32;bit=np.left_shift(np.uint32(1),ids%32)
assert np.all((mask[x,ww]&mask[nx+y,ww]&mask[nx+ny+z,ww]&bit)!=0),"missing CPU CSR membership"
pitch=((w*16+255)//256)*256
hdr=np.fromfile(c/"plane3.raw","<f4").reshape(h,pitch//4)[:,:w*4].reshape(h,w,4)
assert np.isfinite(hdr).all()
yy,xx=np.nonzero(hdr[:,:,3]>0)
cam=np.fromfile(c/"camera.raw","<f4").reshape(-1,4)
xp=(xx.astype(np.float32)+.5)*cam[4,2]*2-1
yp=(yy.astype(np.float32)+.5)*cam[4,3]*2-1
xp*=np.linalg.norm(cam[1,:3]);yp*=np.linalg.norm(cam[2,:3])
zp=hdr[yy,xx,3]
xe,ye,ze=edges[:nx+1],edges[nx+1:nx+ny+2],edges[nx+ny+2:]
valid=(xp>=xe[0])&(xp<=xe[-1])&(yp>=ye[0])&(yp<=ye[-1])&(zp>=ze[0])&(zp<=ze[-1])
x=np.clip(np.searchsorted(xe,xp,side="right")-1,0,nx-1)
y=np.clip(np.searchsorted(ye,yp,side="right")-1,0,ny-1)
z=np.clip(np.searchsorted(ze,zp,side="right")-1,0,nz-1)
# Count candidates once per cluster, not once per pixel per word.
pop=np.unpackbits(np.arange(256,dtype=np.uint8)[:,None],axis=1).sum(axis=1)
counts=np.zeros(nx*ny*nz,dtype=np.int64)
for iz in range(nz):
    for iy in range(ny):
        m=np.bitwise_and(mask[:nx],mask[nx+iy]&mask[nx+ny+iz])
        counts[(iz*ny+iy)*nx:(iz*ny+iy+1)*nx]=pop[m.view(np.uint8)].sum(axis=1)
candidate=int(counts[((z*ny+y)*nx+x)[valid]].sum()+np.count_nonzero(~valid)*lights)
def med(folder,name,key):
    rows=list(csv.DictReader((folder/name).open()))[24:-8]
    return statistics.median(int(r[key])/1e6 for r in rows)
report={"lights":lights,"covered":len(zp),"hdr_changed_pixels":0,
        "cpu_csr_membership_checks":len(ids),"missing":0,"axis_words":len(table),
        "axis_bytes":table.nbytes,"csr_bytes":csr.nbytes,"candidate_visits":candidate,
        "all_light_visits":len(zp)*lights,"fallback_pixels":int(np.count_nonzero(~valid)),
        "reference_resolve_ms":med(a,"timing.csv","resolve_ns"),
        "csr_resolve_ms":med(b,"timing.csv","resolve_ns"),"axis_resolve_ms":med(c,"timing.csv","resolve_ns"),
        "axis_assign_ms":med(c,"axis.csv","assign_ns"),
        "axis_cpu_build_ms":med(c,"clusters.csv","build_ns"),
        "axis_cpu_create_ms":med(c,"clusters.csv","create_ns")}
rgb=hdr[:,:,:3];tone=np.rint(np.clip(rgb*.18/(1+rgb*.18),0,1)**(1/2.2)*255).astype(np.uint8)
Image.fromarray(tone).save(c/"deferred.png")
(c/"comparison.json").write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
