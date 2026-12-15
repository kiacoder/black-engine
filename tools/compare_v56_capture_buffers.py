import hashlib,json
from pathlib import Path
import numpy as np
ROOT=Path('artifacts/visual_guardian')
sets={'slow_chart50':ROOT/'v54_chart50_current_candidate'/'capture','queue_no_chart50':ROOT/'v56_perf_v46config_current'/'capture','queue_chart50':ROOT/'v56_perf_v46config_chart50_current'/'capture'}
def sha(p):
 h=hashlib.sha256()
 with p.open('rb') as f:
  for b in iter(lambda:f.read(1024*1024),b''):h.update(b)
 return h.hexdigest()
def load(p,dtype,shape=None):
 a=np.fromfile(p,dtype)
 return a.reshape(shape) if shape else a
files=['plane0.raw','plane1.raw','plane2.raw','plane3.raw','visibility.raw','emission.raw','light_records.raw','shadow_depth.raw','point_depth.raw','shadow_uniform.raw','raster_plane.raw','camera.raw']
out={'sets':{},'comparisons':{}}
for k,d in sets.items():out['sets'][k]={f:sha(d/f) for f in files if (d/f).is_file()}
for a,b in [('slow_chart50','queue_chart50'),('queue_no_chart50','queue_chart50'),('slow_chart50','queue_no_chart50')]:
 da,db=sets[a],sets[b];common=[f for f in files if (da/f).is_file() and (db/f).is_file()]
 exact=[f for f in common if sha(da/f)==sha(db/f)]
 result={'common_files':len(common),'exact_files':exact,'different_files':[f for f in common if f not in exact]}
 for f,dtype,shape in [('plane3.raw','<f4',(1080,1920,4)),('plane2.raw','<f4',(1080,1920)),('plane1.raw','<f2',(1080,1920,4))]:
  x=load(da/f,dtype,shape).astype('f8');y=load(db/f,dtype,shape).astype('f8');delta=np.abs(x-y)
  result[f]= {'max_abs':float(delta.max()),'p99_abs':float(np.percentile(delta,99)),'mean_abs':float(delta.mean()),'nonzero_values':int(np.count_nonzero(delta))}
  if f=='plane3.raw':
   pix=np.max(delta[:,:,:3],axis=2);result['plane3_rgb_pixels_changed']=int(np.count_nonzero(pix));result['plane3_rgb_max_per_pixel']=float(pix.max())
 out['comparisons'][a+'__'+b]=result
Path(ROOT/'v56_capture_buffer_comparison.json').write_text(json.dumps(out,indent=2),encoding='utf-8')
print(json.dumps(out['comparisons'],indent=2))
