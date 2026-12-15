"""V54: reproduce the exact oriented -> triangle -> planar-chart GI dispatch for contact witnesses."""
import argparse,json,sys
from pathlib import Path
import numpy as np
from bvg_oriented_chart_audit import lookup as oriented_lookup
from bvg_triangle_gi_audit import lookup as triangle_lookup
from verify_bvg_mesh_chart import chart_lookup
from visual_guardian_report import digest
def evaluate(capture,control,contacts,oriented,charts,triangle,resolution):
 cap,ctl=Path(capture),Path(control);w,h=(1280,720) if resolution=="720p" else (1920,1080)
 r=json.loads(Path(contacts).read_text());pairs=r["rows"]
 xy=np.unique(np.array([p[k] for p in pairs for k in ("pixel","outward_pixel")],dtype=int),axis=0);x,y=xy.T
 def read(p,f,dt,ch):return np.fromfile(p/f,dt).reshape(h,w,ch)
 cam=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
 hdr=read(cap,"plane3.raw","<f4",4).astype("f8")
 dep=read(cap,"plane2.raw","<f4",1)[...,0]
 sn=read(cap,"plane1.raw","<f2",4)[...,:3].astype("f8");sn/=np.maximum(np.linalg.norm(sn,axis=-1,keepdims=True),1e-30)
 sl=read(cap,"raster_plane.raw","<f2",4).astype("f8")
 ray=cam[3,:3]+((x+.5)*cam[4,2]*2-1)[:,None]*cam[1,:3]+((y+.5)*cam[4,3]*2-1)[:,None]*cam[2,:3]
 pos=cam[0,:3]+hdr[y,x,3,None]*ray
 dd=-hdr[y,x,3,None]*sl[y,x,:2]/1024/(dep[y,x,None]-cam[4,0])
 dx=ray*dd[:,0,None]+2*cam[4,2]*cam[1,:3]*hdr[y,x,3,None]
 dy=ray*dd[:,1,None]+2*cam[4,3]*cam[2,:3]*hdr[y,x,3,None]
 gn=np.cross(dx,dy);gn/=np.maximum(np.linalg.norm(gn,axis=1,keepdims=True),1e-30);gn[(gn*sn[y,x]).sum(1)<0]*=-1;gn[(sl[y,x,3]<.5)|(dep[y,x]>=1)]=0
 rect=np.fromfile(oriented,"<u4");tri=np.fromfile(triangle,"<u4")
 rm,re=oriented_lookup(rect,pos,gn,sn[y,x])
 tm,te=triangle_lookup(tri,pos,gn,sn[y,x],(rm>=0)|(dep[y,x]>=1))
 cm,ce=chart_lookup(charts,pos,sn[y,x])
 mat=read(cap,"plane0.raw","u1",4)[y,x].astype("f8")/255
 factor=mat[:,:3]*(1-mat[:,3,None])/np.pi
 target=hdr[y,x,:3]-read(ctl,"plane3.raw","<f4",4)[y,x,:3]
 path=np.where(rm>=0,"oriented",np.where(tm>=0,"triangle",np.where(cm>=0,"chart","volume")))
 energy=np.zeros_like(target);energy[rm>=0]=re[rm>=0];energy[(rm<0)&(tm>=0)]=te[(rm<0)&(tm>=0)];m=(rm<0)&(tm<0)&(cm>=0);energy[m]=ce[m]
 pred=energy*factor
 err=np.max(abs(target-pred)/np.maximum(.1,np.maximum(target,pred)),axis=1)
 rows=[]
 for i,p in enumerate(xy):
  rows.append({"pixel":p.tolist(),"path":str(path[i]),"oriented_index":int(rm[i]),"triangle_index":int(tm[i]),"chart_index":int(cm[i]),"actual":target[i].tolist(),"predicted":pred[i].tolist() if path[i]!="volume" else None,"scaled_error":float(err[i]) if path[i]!="volume" else None,"world":pos[i].tolist(),"normal":sn[y[i],x[i]].tolist()})
 counts={k:int(np.sum(path==k)) for k in ("oriented","triangle","chart","volume")}
 per={}
 for k in ("oriented","triangle","chart"):
  e=err[path==k]
  per[k]={"count":int((e<=.003).sum()),"over_003":int((e>.003).sum()),"max_error":float(e.max()) if len(e) else None}
 per["volume"]={"count":0,"not_validated":counts["volume"],"max_error":None}
 known=path!="volume";valid=err[known]
 return {"resolution":resolution,"contact_pairs":len(pairs),"unique_pixels":len(xy),"path_counts":counts,"path_validation":per,"max_scaled_error":float(valid.max()) if len(valid) else None,"over_003":int((valid>.003).sum()),"chart_sha256":digest(charts),"oriented_sha256":digest(oriented),"triangle_sha256":digest(triangle),"rows":rows}
if __name__=="__main__":
 p=argparse.ArgumentParser();p.add_argument("capture");p.add_argument("control");p.add_argument("contacts");p.add_argument("oriented");p.add_argument("charts");p.add_argument("triangle");p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--output",required=True);a=p.parse_args()
 r=evaluate(a.capture,a.control,a.contacts,a.oriented,a.charts,a.triangle,a.resolution)
 Path(a.output).write_text(json.dumps(r,indent=2,allow_nan=False),encoding="utf-8");print(json.dumps({k:v for k,v in r.items() if k!="rows"},indent=2))
