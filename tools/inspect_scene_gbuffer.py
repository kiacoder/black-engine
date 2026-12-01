"""Inspect native scene GBuffer readbacks and compare against forward reference."""
import sys,json,csv,statistics
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw
p=Path(sys.argv[1]);w,h=(1920,1080) if p.name.startswith("1080p") else (1280,720)
def read(i,dtype,channels):
    dt=np.dtype(dtype);pitch=((w*channels*dt.itemsize+255)//256)*256
    a=np.fromfile(p/f"plane{i}.raw",dtype=dt).reshape(h,pitch//dt.itemsize)
    return a[:,:w*channels].copy().reshape(h,w,channels)
a=read(0,"u1",4);n=read(1,"<f2",4).astype(np.float32);z=read(2,"<f4",1)[:,:,0];r=read(3,"u1",4);f=read(4,"u1",4)
mask=z<1
assert np.all(np.isfinite(n)) and np.all(np.isfinite(z)) and np.all((z>=0)&(z<=1))
assert mask.sum()>w*h//10
assert np.all(n[mask,3]>=.0449) and np.all(n[mask,3]<=1)
norm=np.linalg.norm(n[mask,:3],axis=1);assert np.max(np.abs(norm-1))<.002
assert np.all(r[~mask,:3]==0) and np.all(f[~mask,:3]==0)
diff=np.abs(r[:,:,:3].astype(np.int16)-f[:,:,:3].astype(np.int16))
print("coverage",int(mask.sum()),"diff",float(diff.mean()),"max",int(diff.max()),"pixels>2",int(np.any(diff>2,axis=2).sum()))
# CPU reference evaluates the stored material planes, independently of forward raster.
normal=n[:,:,:3]/np.maximum(np.linalg.norm(n[:,:,:3],axis=2,keepdims=True),1e-8)
base=a[:,:,:3].astype(np.float64)/255;metal=a[:,:,3,None].astype(np.float64)/255;rough=n[:,:,3,None].astype(np.float64)
l=np.array([-.4,.8,-.5]);l/=np.linalg.norm(l);v=np.array([-.8,.2,-.3]);v/=np.linalg.norm(v);half=l+v;half/=np.linalg.norm(half)
nl=np.maximum(normal@l,0)[...,None];nh=np.maximum(normal@half,0)[...,None]
spec=np.power(nh,64*(1-rough)+4*rough)*nl
rgb=np.clip(base*(.14+.68*nl)*(1-.65*metal)+(.04*(1-metal)+base*metal)*spec*.24,0,1)
cpu=np.where(mask[:,:,None],np.rint(rgb*255),0).astype(np.int16)
cpu_diff=np.abs(cpu-r[:,:,:3]);assert cpu_diff.max()<=1
assert diff.max()<=5 and np.mean(diff)<.5
def png(name,rgb):
    Image.fromarray(np.ascontiguousarray(rgb.astype(np.uint8))).save(p/(name+".png"))
def scalar(x):
    return np.repeat(np.clip(x[:,:,None],0,1)*255,3,axis=2)
png("albedo",np.power(a[:,:,:3]/255,1/2.2)*255)
png("normal",np.where(mask[:,:,None],(n[:,:,:3]*.5+.5)*255,0))
png("roughness",scalar(n[:,:,3]));png("metallic",scalar(a[:,:,3]/255))
# Perspective depth display: near=.12 far=100000 (Station 04).
near,far=.12,100000
linear=near*far/(far-z.astype(np.float64)*(far-near))
png("depth",scalar(np.where(mask,1-np.clip(np.log1p(linear)/np.log1p(40),0,1),0)))
png("deferred",np.power(r[:,:,:3]/255,1/2.2)*255);png("forward",np.power(f[:,:,:3]/255,1/2.2)*255)
png("difference_x32",np.minimum(diff*32,255))
parts=["albedo","normal","roughness","metallic","depth","deferred","forward","difference_x32"]
tw,th=640,360
sheet=Image.new("RGB",(tw*2,(th+26)*4),(22,28,36));d=ImageDraw.Draw(sheet)
for i,name in enumerate(parts):
    x=i%2*tw;y=i//2*(th+26)
    d.text((x+8,y+5),name,fill="white")
    sheet.paste(Image.open(p/(name+".png")).resize((tw,th),Image.Resampling.LANCZOS),(x,y+26))
sheet.save(p/"gallery.png")
rows=list(csv.DictReader((p/"timing.csv").open()))
rows=rows[24:-8] if len(rows)>=80 else rows[4:15]
stats={k:statistics.median(float(x[k])/1e6 for x in rows) for k in rows[0] if k not in ("frame","forward_first")}
stats["combined_gpu_ms"]=statistics.median((int(x["geometry_ns"])+int(x["resolve_ns"]))/1e6 for x in rows)
report=dict(width=w,height=h,coverage=int(mask.sum()),normal_error=float(np.max(np.abs(norm-1))),cpu_max=int(cpu_diff.max()),forward_mae=float(diff.mean()),forward_max=int(diff.max()),forward_pixels_gt2=int(np.any(diff>2,axis=2).sum()),samples=len(rows),median_ms=stats)
if "forward_first" in rows[0]:
    report["order_medians"]={}
    for order in ("0","1"):
        subset=[x for x in rows if x["forward_first"]==order]
        report["order_medians"][order]=dict(n=len(subset),geometry_ms=statistics.median(int(x["geometry_ns"])/1e6 for x in subset),resolve_ms=statistics.median(int(x["resolve_ns"])/1e6 for x in subset),forward_ms=statistics.median(int(x["forward_ns"])/1e6 for x in subset),deferred_ms=statistics.median((int(x["geometry_ns"])+int(x["resolve_ns"]))/1e6 for x in subset))
(p/"metrics.json").write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
