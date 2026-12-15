"""Verify native separated sun mask and compare unshadowed clustered HDR."""
import argparse,csv,json,statistics
from pathlib import Path
import numpy as np
from PIL import Image
p=argparse.ArgumentParser();p.add_argument("reference",type=Path);p.add_argument("shadow",type=Path)
p.add_argument("--resolution",choices=["720p","1080p"],default="720p");args=p.parse_args()
a,b=args.reference,args.shadow;w,h=(1280,720) if args.resolution=="720p" else (1920,1080)
def plane(folder,name,dt,n):
    dt=np.dtype(dt);pitch=(w*n*dt.itemsize+255)//256*256
    return np.fromfile(folder/name,dt).reshape(h,pitch//dt.itemsize)[:,:w*n].reshape(h,w,n)
for name in ["camera.raw","light_records.raw","plane0.raw","plane1.raw","plane2.raw","plane4.raw"]:
    assert (a/name).read_bytes()==(b/name).read_bytes(),name
su=np.fromfile(b/"shadow_uniform.raw","<f4").astype(np.float64)
assert len(su)==64
cam=su[:20].reshape(5,4);mat=su[20:36].reshape(4,4);bias=su[36]
dep=np.fromfile(b/"shadow_depth.raw","<f4").reshape(2048,2048)
assert np.isfinite(dep).all() and (dep>=0).all() and (dep<=1).all() and (dep<1).any()
depth=plane(b,"plane2.raw","<f4",1)[:,:,0]
vis=plane(b,"visibility.raw","u1",4)
filtered=su[37]>=.5
assert (filtered or np.isin(vis[:,:,:3],[0,255]).all()) and (vis[:,:,0]==vis[:,:,1]).all() and (vis[:,:,0]==vis[:,:,2]).all() and (vis[:,:,3]==255).all()
covered=depth<1;yy,xx=np.nonzero(covered)
assert len(xx)>0 and (vis[~covered,0]==255).all()
eye,right,up,forward=cam[:4,:3];A,B,iw,ih=cam[4]
ndc=np.column_stack(((xx+.5)*iw*2-1,(yy+.5)*ih*2-1))
ray=forward+ndc[:,0,None]*right+ndc[:,1,None]*up
z=B/(depth[covered].astype(np.float64)-A)
pos=eye+ray*z[:,None]
q=np.column_stack((pos,np.ones(len(pos))))@mat
uv=(q[:,:2]*[1,-1]*.5+.5)*2048
inside=(uv>=0).all(1)&(uv<2048).all(1)&(q[:,2]>=0)&(q[:,2]<=1)
pix=np.clip(np.floor(uv).astype(np.int32),0,2047)
stored=dep[pix[:,1],pix[:,0]]
expected=(~inside|(q[:,2]-bias<=stored)).astype(np.float64)
actual=vis[yy,xx,0].astype(np.float64)/255
# CPU FP64 reconstruction vs GPU float: edge and comparison ambiguity.
edge=np.min(np.abs(uv-np.rint(uv)),axis=1)<.01
ambiguous=edge|(np.abs(q[:,2]-bias-stored)<2e-6)|(np.abs(q[:,2])<2e-6)|(np.abs(q[:,2]-1)<2e-6)
if filtered:
    t=uv-.5;origin=np.floor(t).astype(np.int32)-1;f=t-np.floor(t)
    wx=np.column_stack((1-f[:,0],2-f[:,0],1+f[:,0],f[:,0]))
    wy=np.column_stack((1-f[:,1],2-f[:,1],1+f[:,1],f[:,1]))
    expected=np.zeros(len(q))
    for j in range(4):
        for i in range(4):
            px=origin[:,0]+i;py=origin[:,1]+j
            valid=(px>=0)&(px<2048)&(py>=0)&(py<2048)
            val=np.where(valid,dep[np.clip(py,0,2047),np.clip(px,0,2047)],1.)
            expected+=wx[:,i]*wy[:,j]*(q[:,2]-bias<=val)/16
            ambiguous|=inside&valid&(np.abs(q[:,2]-bias-val)<2e-6)
    expected=np.where(inside,expected,1.)
error=np.abs(np.rint(expected*255)-np.rint(actual*255))
mismatch=(error>(1 if filtered else 0))&~ambiguous
assert not mismatch.any(),(int(mismatch.sum()),float(error[~ambiguous].max()))
hdr=plane(b,"plane3.raw","<f4",4);ref=plane(a,"plane3.raw","<f4",4)
assert np.isfinite(hdr).all() and (hdr[:,:,:3]>=0).all()
assert np.array_equal(hdr[:,:,3],ref[:,:,3])
# Different compiled shaders may fuse/reassociate arithmetic. Require a small
# scale-aware tolerance, then independently check removed sun radiance.
lit=vis[:,:,0]==255
diff=hdr[:,:,:3].astype(np.float64)-ref[:,:,:3].astype(np.float64)
lit_error=float(np.max(np.abs(diff[lit])/np.maximum(.1,ref[lit,:3])))
assert lit_error<2e-6,lit_error
assert np.all(diff<=2e-6*np.maximum(.1,ref[:,:,:3])+1e-6)
a0=plane(b,"plane0.raw","u1",4)[covered].astype(np.float64)/255
n0=plane(b,"plane1.raw","<f2",4)[covered].astype(np.float64)
unit=lambda x:x/np.maximum(np.linalg.norm(x,axis=1,keepdims=True),1e-20)
n=unit(n0[:,:3]);v=unit(-ray);rough=n0[:,3:4];base=a0[:,:3];metal=a0[:,3:4]
camera=np.fromfile(b/"camera.raw","<f4").astype(np.float64).reshape(-1,4)
l=np.broadcast_to(camera[5,:3],n.shape);incoming=camera[6,:3]*camera[6,3]
nl=np.maximum(np.sum(n*l,axis=1,keepdims=True),0);nv=np.maximum(np.sum(n*v,axis=1,keepdims=True),0)
hv=l+v;half=unit(hv);nh=np.maximum(np.sum(n*half,axis=1,keepdims=True),0);vh=np.maximum(np.sum(v*half,axis=1,keepdims=True),0)
a2=rough**4;den=(1-nh*nh)+nh*nh*a2
D=a2/(np.pi*np.maximum(den*den,1e-14))
smith=.5/np.maximum(nl*np.sqrt(nv*nv*(1-a2)+a2)+nv*np.sqrt(nl*nl*(1-a2)+a2),1e-7)
f0=.04*(1-metal)+base*metal;F=f0+(1-f0)*(1-vh)**5
sun=np.where((nl>0)&(nv>0)&(np.sum(hv*hv,axis=1,keepdims=True)>=1e-10),((1-F)*(1-metal)*base/np.pi+D*smith*F)*incoming*nl,0)
expected_delta=(1-actual[:,None])*sun
removed=-diff[covered]
rel=np.abs(removed-expected_delta)/np.maximum(.1,ref[covered,:3])
assert np.percentile(rel,99.9)<.001 and np.max(rel)<.02,(np.percentile(rel,99.9),np.max(rel))
changed=int(np.any(diff!=0,axis=2).sum())
assert changed>0 and (actual<1).any()
def med(name,key):
    rows=list(csv.DictReader((b/name).open()))[24:-8];return statistics.median(int(r[key])/1e6 for r in rows)
report={"covered":len(xx),"shadowed":int((actual==0).sum()),"lit_or_fallback":int((actual==1).sum()),"partial":int(((actual>0)&(actual<1)).sum()),"outside_map":int((~inside).sum()),"filtered":bool(filtered),"bias_normalized":float(bias),"mean_visibility":float(actual.mean()),"max_unambiguous_mask_lsb_error":float(error[~ambiguous].max()),
"unambiguous_oracle_checks":int((~ambiguous).sum()),"ambiguous":int(ambiguous.sum()),"mismatch":int(mismatch.sum()),
"raw_oracle_disagreements":int((error>(1 if filtered else 0)).sum()),"changed_hdr_pixels":changed,
"lit_max_relative_error":lit_error,"sun_oracle_p999_relative":float(np.percentile(rel,99.9)),
"sun_oracle_max_relative":float(np.max(rel)),
"shadow_raster":list(csv.DictReader((b/"sun_raster.csv").open()))[0],
"mask_gpu_ms":med("visibility.csv","visibility_ns"),"resolve_gpu_ms":med("timing.csv","resolve_ns")}
tone=lambda v: np.rint(np.clip(v*.18/(1+v*.18),0,1)**(1/2.2)*255).astype(np.uint8)
Image.fromarray(tone(hdr[:,:,:3])).save(b/"deferred.png")
Image.fromarray(vis[:,:,:3]).save(b/"visibility.png")
(b/"comparison.json").write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
