"""CPU-only predicted filtered masks from retained native depth, NOT GPU captures."""
import json
from pathlib import Path
import numpy as np
from PIL import Image
import sys
a,b,out=map(Path,sys.argv[1:]);out.mkdir(parents=True,exist_ok=True)
w,h=1280,720
su=np.fromfile(b/"shadow_uniform.raw","<f4").astype(np.float64)
cam=su[:20].reshape(5,4);mat=su[20:36].reshape(4,4)
dep=np.fromfile(b/"shadow_depth.raw","<f4").reshape(2048,2048)
depth=np.fromfile(b/"plane2.raw","<f4").reshape(h,w)
covered=depth<1;yy,xx=np.nonzero(covered)
eye,right,up,forward=cam[:4,:3];A,B,iw,ih=cam[4]
ndc=np.column_stack(((xx+.5)*iw*2-1,(yy+.5)*ih*2-1))
ray=forward+ndc[:,0,None]*right+ndc[:,1,None]*up
z=B/(depth[covered].astype(np.float64)-A)
pos=eye+ray*z[:,None];q=np.column_stack((pos,np.ones(len(pos))))@mat
uv=(q[:,:2]*[1,-1]*.5+.5)*2048
inside=(uv>=0).all(1)&(uv<2048).all(1)&(q[:,2]>=0)&(q[:,2]<=1)
t=uv-.5;origin=np.floor(t).astype(np.int32)-1;f=t-np.floor(t)
wx=np.column_stack((1-f[:,0],2-f[:,0],1+f[:,0],f[:,0]))
wy=np.column_stack((1-f[:,1],2-f[:,1],1+f[:,1],f[:,1]))
old=np.fromfile(b/"visibility.raw","u1").reshape(h,w,4)[:,:,0]
ref=np.fromfile(a/"plane3.raw","<f4").reshape(h,w,4)
a0=np.fromfile(b/"plane0.raw","u1").reshape(h,w,4)[covered].astype(np.float64)/255
n0=np.fromfile(b/"plane1.raw","<f2").reshape(h,w,4)[covered].astype(np.float64)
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
report={}
for name,bias in (("pcf_6cm",su[36]),("pcf_3cm",su[36]/2)):
    vis=np.zeros(len(q))
    for j in range(4):
        for i in range(4):
            px=origin[:,0]+i;py=origin[:,1]+j
            valid=(px>=0)&(px<2048)&(py>=0)&(py<2048)
            val=np.where(valid,dep[np.clip(py,0,2047),np.clip(px,0,2047)],1.)
            vis+=wx[:,i]*wy[:,j]*(q[:,2]-bias<=val)/16
    mask=np.full((h,w),255,dtype=np.uint8)
    mask[covered]=np.rint(np.clip(np.where(inside,vis,1.),0,1)*255).astype(np.uint8)
    rgb=ref[:,:,:3].astype(np.float64)
    rgb[covered]-=(1-mask[covered,None]/255)*sun
    rgb=np.maximum(rgb,0)
    Image.fromarray(mask).save(out/(name+"_CPU_mask.png"))
    Image.fromarray(np.rint(np.clip(rgb*.18/(1+rgb*.18),0,1)**(1/2.2)*255).astype(np.uint8)).save(out/(name+"_CPU_preview.png"))
    report[name]={"partial":int(((mask>0)&(mask<255)).sum()),"lit":int((mask==255).sum()),"dark":int((mask==0).sum()),"mean_visibility":float(mask.mean()/255),"changed_mask_pixels":int((mask!=old).sum())}
(out/"cpu_prediction.json").write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
