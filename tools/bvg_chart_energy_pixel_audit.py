import json,sys
from pathlib import Path
import numpy as np
sys.path.insert(0,"tools")
from verify_bvg_mesh_chart import chart_lookup
from visual_guardian_report import digest
root=Path("artifacts/visual_guardian")
def inspect(name,control,chartfile,xy=(735,616)):
 cap=root/name/"capture"; ctl=root/control/"capture"
 w,h=1920,1080;x,y=xy
 cam=np.fromfile(cap/"camera.raw","<f4").reshape(48,4)
 hdr=np.fromfile(cap/"plane3.raw","<f4").reshape(h,w,4)
 dep=hdr[y,x,3]
 ray=cam[3,:3]+((x+.5)*cam[4,2]*2-1)*cam[1,:3]+((y+.5)*cam[4,3]*2-1)*cam[2,:3]
 world=cam[0,:3]+ray*dep
 norm=np.fromfile(cap/"plane1.raw","<f2").reshape(h,w,4)[y,x,:3].astype("f8")
 norm/=max(np.linalg.norm(norm),1e-30)
 mat=np.fromfile(cap/"plane0.raw","u1").reshape(h,w,4)[y,x].astype("f8")/255
 direct=np.fromfile(ctl/"plane3.raw","<f4").reshape(h,w,4)[y,x,:3]
 actual=hdr[y,x,:3]-direct
 idx,e=chart_lookup(chartfile,world[None,:],norm[None,:])
 factor=mat[:3]*(1-mat[3])/np.pi;pred=e[0]*factor
 c32=cam32=np.fromfile(cap/"camera.raw","<f4").reshape(48,4)
 ndcx=np.float32(np.float32(x+.5)*cam32[4,2]*np.float32(2)-np.float32(1))
 ndcy=np.float32(np.float32(y+.5)*cam32[4,3]*np.float32(2)-np.float32(1))
 ray32=np.float32(cam32[3,:3]+ndcx*cam32[1,:3]+ndcy*cam32[2,:3])
 world32=np.float32(cam32[0,:3]+ray32*np.float32(dep))
 idx32,e32=chart_lookup(chartfile,world32.astype("f8")[None,:],norm[None,:])
 q=4+10*int(idx[0]);f=np.fromfile(chartfile,"<u4");fc,ww,hh,off=map(int,f[q:q+4]);vals=f[q+4:q+9].view("<f4");lo,hi=vals[1:3],vals[3:5]
 uv=np.delete(world32,fc//2).astype("f4")
 qf=np.float32(np.clip((uv-lo)/(hi-lo),0,1)*np.array([ww-1,hh-1],dtype="f4"))
 a=np.floor(qf).astype(int);b=np.minimum(a+1,[ww-1,hh-1]);t=np.float32(qf-a)
 data=f[off:off+4*ww*hh].view("<f4").reshape(hh,ww,4)[...,:3]
 e00=data[a[1],a[0]];e10=data[a[1],b[0]];e01=data[b[1],a[0]];e11=data[b[1],b[0]]
 gpuE=np.float32(np.float32(e00*(1-t[0])+e10*t[0])*(1-t[1])+np.float32(e01*(1-t[0])+e11*t[0])*t[1])
 gpuPred=gpuE.astype("f8")*factor
 return {"capture":name,"control":control,"pixel":xy,"depth":float(dep),"world_fp64":world.tolist(),"world_fp32":world32.tolist(),"world_delta":(world32-world).tolist(),"normal":norm.tolist(),"material_rgba":mat.tolist(),"chart":int(idx[0]),"chart_energy_fp64":e[0].tolist(),"chart_energy_gpu_fp32_emulation":gpuE.tolist(),"chart_energy_delta":(gpuE-e[0]).tolist(),"chart_uv_q_fp32":qf.tolist(),"chart_uv_frac_fp32":t.tolist(),"texel_indices":[a.tolist(),b.tolist()],"texels":[e00.tolist(),e10.tolist(),e01.tolist(),e11.tolist()],"factor":factor.tolist(),"actual":actual.tolist(),"predicted_fp64":pred.tolist(),"predicted_fp32_emulation":gpuPred.tolist(),"ratio":(actual/np.maximum(pred,1e-30)).tolist(),"error_fp64":(actual-pred).tolist(),"error_fp32":(actual-gpuPred).tolist(),"hdr_sha":digest(cap/"plane3.raw"),"control_sha":digest(ctl/"plane3.raw")}
for args in [("v53_main_a1","v54_gi_zero_control","artifacts/project-horizon/analysis/gi_quality_v31_operations_repaired/surface_mesh_refined_runtime.field"),("v54_chart50_current_candidate","v54_chart50_current_gi_zero","artifacts/project-horizon/analysis/gi_quality_v31_operations_repaired/surface_mesh_refined_v54_chart50.field")]:
 r=inspect(*args);print(json.dumps(r,indent=2))
