"""Create spatially stratified GI-only/direct-only LFX witness pairs for V56."""
import argparse,json,hashlib
from pathlib import Path
import numpy as np
from PIL import Image
LUMA=np.array([.2126,.7152,.0722],dtype="f8")
def sha(p):
 h=hashlib.sha256()
 with Path(p).open("rb") as f:
  for b in iter(lambda:f.read(1024*1024),b""):h.update(b)
 return h.hexdigest()
def choose(mask,count):
 y,x=np.nonzero(mask)
 if not len(x):return []
 h,w=mask.shape;bins=max(1,int(np.ceil(np.sqrt(count))));groups=(y*bins//h)*bins+x*bins//w;sel=[]
 for k in np.unique(groups):
  ids=np.flatnonzero(groups==k);sel.append(int(ids[len(ids)//2]))
 target=min(count,len(x))
 if len(sel)<target:
  remain=np.setdiff1d(np.arange(len(x)),np.asarray(sel,dtype=int));extra=remain[np.linspace(0,len(remain)-1,target-len(sel),dtype=int)];sel.extend(map(int,extra))
 if len(sel)>target:sel=[sel[i] for i in np.linspace(0,len(sel)-1,target,dtype=int)]
 return [(int(x[i]),int(y[i])) for i in sel]
def main():
 p=argparse.ArgumentParser();p.add_argument('--report',type=Path,required=True);p.add_argument('--capture',type=Path,required=True);p.add_argument('--control',type=Path,required=True);p.add_argument('--template',type=Path,required=True);p.add_argument('--samples',type=int,default=12);p.add_argument('--output',type=Path,required=True);a=p.parse_args()
 h,w=1080,1920;cap=a.capture;ctl=a.control
 def read(name,dt,ch):return np.fromfile(cap/name,dt).reshape(h,w,ch)
 hdr=read('plane3.raw','<f4',4)[...,:3].astype('f8')
 direct=np.fromfile(ctl/'plane3.raw','<f4').reshape(h,w,4)[...,:3].astype('f8')
 base=read('plane0.raw','u1',4).astype('f8')/255
 normal=read('plane1.raw','<f2',4).astype('f8')
 depth=read('plane2.raw','<f4',1)[...,0].astype('f8')
 sun=read('visibility.raw','u1',4)[...,0].astype('f8')/255
 emission=read('emission.raw','<f2',4).astype('f8')
 leaf=emission[...,3]>1;alb=base[...,:3]@LUMA
 valid=(depth<1)&~leaf&(alb>.035)&(base[...,3]<.25)&(normal[...,3]>.3)&(emission[...,:3].max(2)<1e-5)
 valid&=np.abs(np.linalg.norm(normal[...,:3],axis=2)-1)<.01
 gi=np.maximum(hdr-direct,0)@LUMA/np.maximum(alb,.035);dl=direct@LUMA/np.maximum(alb,.035)
 metrics={'BVG-LFX-010':(np.log(np.maximum(gi,.002)),gi),'BVG-LFX-011':(np.log(np.maximum(dl,.002)),dl)}
 report=json.loads(a.report.read_text(encoding='utf-8-sig'));template=json.loads(a.template.read_text(encoding='utf-8-sig'))
 rows=[];scales=sorted({max(1,round(v*h/720)) for v in (1,3,7,15)});maxscale=max(1,round(3*h/720))
 for code in ('BVG-LFX-010','BVG-LFX-011'):
  check=next(q for q in report['checks'] if q['id']==code);mask=np.asarray(Image.open(a.report.parent/check['diagnostic_mask']).convert('L'))>0
  if int(mask.sum())!=check['affected_pixels']:raise ValueError(code+' mask count mismatch')
  vlog,vproxy=metrics[code]
  for x,y in choose(mask,a.samples):
   best=None
   for s in scales:
    if s>maxscale:continue
    for dy,dx in ((0,s),(s,0),(s,s),(s,-s)):
     ax,ay=x-dx,y-dy;bx,by=x+dx,y+dy
     if min(ax,ay,bx,by)<0 or max(ax,bx)>=w or max(ay,by)>=h:continue
     if not(valid[y,x] and valid[ay,ax] and valid[by,bx]):continue
     if min(float(normal[y,x,:3]@normal[ay,ax,:3]),float(normal[y,x,:3]@normal[by,bx,:3]))<=.965:continue
     if max(abs(float(normal[y,x,3]-normal[ay,ax,3])),abs(float(normal[y,x,3]-normal[by,bx,3])))>=.08:continue
     if max(abs(float(base[y,x,3]-base[ay,ax,3])),abs(float(base[y,x,3]-base[by,bx,3])))>=.05:continue
     if max(float(np.max(abs(base[y,x,:3]-base[ay,ax,:3]))),float(np.max(abs(base[y,x,:3]-base[by,bx,:3]))))>=.11:continue
     if abs(2*depth[y,x]-depth[ay,ax]-depth[by,bx])>=.0015*max(.002,1-depth[y,x]):continue
     if max(abs(float(sun[y,x]-sun[ay,ax])),abs(float(sun[y,x]-sun[by,bx])))>=.035:continue
     da=abs(float(vlog[y,x]-vlog[ay,ax]));db=abs(float(vlog[y,x]-vlog[by,bx]));jump=max(da,db);flat=min(da,db)
     absolute=max(abs(float(vproxy[y,x]-vproxy[ay,ax])),abs(float(vproxy[y,x]-vproxy[by,bx])))
     if jump<=np.log(1.5) or flat>=.09 or absolute<=.02:continue
     outward=[ax,ay] if da>=db else [bx,by]
     q={'mask':code,'pixel':[x,y],'outward_pixel':outward,'class':'gi_only' if code.endswith('010') else 'direct_only','scale':s,'offset':[dx,dy],'jump':jump,'flat':flat,'absolute_delta':absolute}
     if best is None or jump>best['jump']:best=q
   if best is None:raise ValueError(f'No eligible detector pair for {code} at {(x,y)}')
   rows.append(best)
 out=dict(template);out['rows']=rows
 if sha(cap/'plane3.raw')!=out['target_hdr_sha256'] or sha(ctl/'plane3.raw')!=out['control_hdr_sha256']:raise ValueError('capture/control HDR hash differs from contact template')
 for name,hsh in out['source_sha256'].items():
  if sha(cap/name)!=hsh:raise ValueError('capture source hash differs: '+name)
 a.output.write_text(json.dumps(out,indent=2),encoding='utf-8')
 print(json.dumps({'pairs':len(rows),'by_mask':{k:sum(r['mask']==k for r in rows) for k in ('BVG-LFX-010','BVG-LFX-011')},'output':str(a.output)},indent=2))
if __name__=='__main__':main()
