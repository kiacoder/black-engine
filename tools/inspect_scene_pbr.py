"""Validate HDR scene PBR captures and depth vs reciprocal raster W."""
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw
import sys,json,csv,statistics
p=Path(sys.argv[1]);w,h=(1920,1080) if p.name.startswith("1080p") else (1280,720)
def read(i,dtype,n):
    dt=np.dtype(dtype);pitch=((w*n*dt.itemsize+255)//256)*256
    return np.fromfile(p/f"plane{i}.raw",dtype=dt).reshape(h,pitch//dt.itemsize)[:,:w*n].copy().reshape(h,w,n)
a=read(0,"u1",4);n=read(1,"<f2",4).astype(np.float32);z=read(2,"<f4",1)[:,:,0];r=read(3,"<f4",4);f=read(4,"<f4",4)
cam=np.fromfile(p/"camera.raw","<f4").astype(np.float64).reshape(-1,4)
assert cam.shape==(48,4)
eye,right,up,forward=cam[:4,:3];A,B,iw,ih=cam[4];sun=cam[5,:3];lights=int(cam[5,3]);sunRgb=cam[6,:3]*cam[6,3]
assert all(np.isfinite(v).all() for v in (r,f,n,z))
mask=z<1
assert np.array_equal(mask,r[:,:,3]>0) and np.array_equal(mask,f[:,:,3]>0) and mask.sum()>w*h//10
assert np.all(r[:,:,:3]>=0) and np.all(f[:,:,:3]>=0)
assert np.all(n[mask,3]>=.0449) and np.all(n[mask,3]<=1)
def stats(x):
    return dict(mean=float(np.mean(x)),p95=float(np.percentile(x,95)),p99=float(np.percentile(x,99)),max=float(np.max(x)))
yy,xx=np.nonzero(mask)
ray=forward[None,:]+(((xx+.5)*iw*2-1)[:,None]*right)+(((yy+.5)*ih*2-1)[:,None]*up)
delta=np.abs(r[mask,3]-f[mask,3])
world_error=delta*np.linalg.norm(ray,axis=1)
assert np.max(delta/np.maximum(f[mask,3],.1))<.002
# Independently calculate FP64 camera-ray depth and compare to GPU output.
dist=B/(z[mask].astype(np.float64)-A)
assert np.max(np.abs(dist-r[mask,3])/np.maximum(dist,.1))<.00001
# Independently evaluate stored planes on a fixed random sample.
rng=np.random.default_rng(20261201);sel=rng.choice(len(xx),size=min(100000,len(xx)),replace=False)
x=xx[sel];y=yy[sel];ray=ray[sel];pos=eye+ray*dist[sel,None]
def unit(x):return x/np.maximum(np.linalg.norm(x,axis=1,keepdims=True),1e-20)
v=unit(-ray);normal=unit(n[y,x,:3].astype(np.float64));rough=n[y,x,3,None].astype(np.float64)
base=a[y,x,:3].astype(np.float64)/255;metal=a[y,x,3,None].astype(np.float64)/255
def brdf(l,incoming):
    l=np.broadcast_to(l,normal.shape)
    nl=np.clip(np.sum(normal*l,axis=1,keepdims=True),0,1);nv=np.clip(np.sum(normal*v,axis=1,keepdims=True),0,1)
    hv=l+v;half=unit(hv);nh=np.clip(np.sum(normal*half,axis=1,keepdims=True),0,1);vh=np.clip(np.sum(v*half,axis=1,keepdims=True),0,1)
    a2=rough**4;D=a2/(np.pi*np.maximum(((1-nh**2)+nh**2*a2)**2,1e-14))
    vis=.5/np.maximum(nl*np.sqrt(nv**2*(1-a2)+a2)+nv*np.sqrt(nl**2*(1-a2)+a2),1e-7)
    f0=.04*(1-metal)+base*metal;F=f0+(1-f0)*(1-vh)**5
    return np.where((nl>0)&(nv>0)&(np.sum(hv*hv,axis=1,keepdims=True)>1e-10),((1-F)*(1-metal)*base/np.pi+D*vis*F)*incoming*nl,0)
cpu=brdf(sun,sunRgb)
for i in range(lights):
    pr,ci=cam[7+2*i:9+2*i];d=pr[:3]-pos;d2=np.sum(d*d,axis=1,keepdims=True);q=d2/pr[3]**2
    atten=np.where((d2<pr[3]**2)&(d2>=1e-8),ci[3]*np.maximum(1-q*q,0)**2/np.maximum(d2,.01),0)
    cpu+=brdf(unit(d),ci[:3]*atten)
cpuerr=np.abs(cpu-r[y,x,:3]);cpurel=cpuerr/np.maximum(np.abs(cpu),.1)
assert np.percentile(cpurel,99.9)<.001 and np.max(cpurel)<.05
d=np.abs(r[:,:,:3]-f[:,:,:3]);rel=d/np.maximum(f[:,:,:3],.1)
def tone(x):return np.rint(np.clip(x*.18/(1+x*.18),0,1)**(1/2.2)*255).astype(np.uint8)
rt,ft=tone(r[:,:,:3]),tone(f[:,:,:3]);td=np.abs(rt.astype(np.int16)-ft.astype(np.int16))
def png(name,x):Image.fromarray(np.ascontiguousarray(x.astype(np.uint8))).save(p/(name+".png"))
png("deferred",rt);png("forward",ft);png("difference_x16",np.minimum(td*16,255))
png("distance",np.repeat(np.clip(1-np.log1p(r[:,:,3])/np.log(41),0,1)[:,:,None]*255,3,axis=2))
sheet=Image.new("RGB",(1280,772),(20,26,34));draw=ImageDraw.Draw(sheet)
for i,name in enumerate(("deferred","forward","distance","difference_x16")):
    x=i%2*640;y=i//2*386;draw.text((x+8,y+5),name,fill="white")
    sheet.paste(Image.open(p/(name+".png")).resize((640,360),Image.Resampling.LANCZOS),(x,y+26))
sheet.save(p/"gallery.png")
rows=list(csv.DictReader((p/"timing.csv").open()))[24:-8]
timings={k:statistics.median(int(x[k])/1e6 for x in rows) for k in ("geometry_ns","resolve_ns","forward_ns")}
timings["deferred_ms"]=statistics.median((int(x["geometry_ns"])+int(x["resolve_ns"]))/1e6 for x in rows)
report=dict(width=w,height=h,covered=int(mask.sum()),lights=lights,world_position_error_m=stats(world_error),relative_distance_error=stats(delta/np.maximum(f[mask,3],.1)),cpu_relative_error=stats(cpurel),cpu_samples=len(sel),hdr_difference=stats(d),hdr_relative_error=stats(rel),display_difference=stats(td),display_pixels_gt2=int(np.any(td>2,axis=2).sum()),samples=len(rows),median_ms=timings)
(p/"metrics.json").write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
