"""V54: reproduce the shader's bounded chart lower-bound search vs exhaustive CPU lookup."""
import argparse,json
from pathlib import Path
import numpy as np
from verify_bvg_mesh_chart import chart_lookup
from visual_guardian_report import digest
def evaluate(capture,contacts,charts,resolution):
 cap=Path(capture);contact=json.loads(Path(contacts).read_text());field=np.fromfile(charts,"<u4")
 n=int(field[2]);rec=field[4:4+10*n].reshape(-1,10);data=field.view("<f4")
 w,h=(1280,720) if resolution=="720p" else (1920,1080)
 cam=np.fromfile(cap/"camera.raw","<f4").reshape(48,4)
 depth=np.fromfile(cap/"plane3.raw","<f4").reshape(h,w,4)[:,:,3]
 normal=np.fromfile(cap/"plane1.raw","<f2").reshape(h,w,4)[:,:,:3].astype("f8")
 normal/=np.maximum(np.linalg.norm(normal,axis=2,keepdims=True),1e-30)
 pairs=[p for p in contact["rows"]]
 xy=np.unique(np.array([p[k] for p in pairs for k in ("pixel","outward_pixel")],dtype=int),axis=0)
 x,y=xy.T
 world=cam[0,:3]+depth[y,x,None]*(cam[3,:3]+((x+.5)*cam[4,2]*2-1)[:,None]*cam[1,:3]+((y+.5)*cam[4,3]*2-1)[:,None]*cam[2,:3])
 linear,energy=chart_lookup(charts,world,normal[y,x])
 def shader_match(pos,nrm):
  axis=int(np.argmax(np.abs(nrm)));sgn=nrm[axis]
  if abs(sgn)<.98:return -1
  face=axis*2+(sgn<0);uv=np.delete(pos,axis)
  i=face;q=rec[i];pl=float(data[4+10*i+4]);lo=data[4+10*i+5:4+10*i+7];hi=data[4+10*i+7:4+10*i+9]
  if abs(pos[axis]-pl)<=.004 and np.all(uv>=lo-.001) and np.all(uv<=hi+.001):return i
  first,last=6,n;target=pos[axis]-.0015
  while first<last:
   mid=first+(last-first)//2;q=rec[mid];pl=float(data[4+10*mid+4])
   if int(q[0])<face or (int(q[0])==face and pl<target):first=mid+1
   else:last=mid
  if first>=n:return -1
  q=rec[first];pl=float(data[4+10*first+4]);lo=data[4+10*first+5:4+10*first+7];hi=data[4+10*first+7:4+10*first+9]
  if int(q[0])!=face or abs(pl-pos[axis])>.0015 or np.any(uv<lo-.001) or np.any(uv>hi+.001):return -1
  return first
 shader=np.array([shader_match(p,nm) for p,nm in zip(world,normal[y,x])],dtype="i4")
 mismatches=[]
 for i,(li,si) in enumerate(zip(linear,shader)):
  if int(li)!=int(si):
   mismatches.append({"pixel":xy[i].tolist(),"linear_chart":int(li),"shader_chart":int(si),"world":world[i].tolist(),"normal":normal[y[i],x[i]].tolist()})
 return {"resolution":resolution,"charts":n,"contact_pixels":len(xy),"linear_covered":int((linear>=0).sum()),"shader_covered":int((shader>=0).sum()),"same_index":int((linear==shader).sum()),"search_mismatches":len(mismatches),"examples":mismatches[:32],"chart_sha256":digest(charts)}
if __name__=="__main__":
 p=argparse.ArgumentParser();p.add_argument("capture");p.add_argument("contacts");p.add_argument("charts");p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--output",required=True);a=p.parse_args()
 r=evaluate(a.capture,a.contacts,a.charts,a.resolution)
 Path(a.output).write_text(json.dumps(r,indent=2,allow_nan=False),encoding="utf-8")
 print(json.dumps(r,indent=2))
