import csv,json,math,statistics
from pathlib import Path
import numpy as np
root=Path('artifacts/visual_guardian')
names=['v54_chart50_base','v54_chart50_candidate','v54_chart50_current_candidate','v56_perf_base_current','v56_perf_candidate_current_r1','v56_perf_v46config_current','v56_perf_v46config_chart50_current','v46_main_final']
def rows(path):return list(csv.DictReader(path.open(newline='')))
def add_pass(series,name,values):
 a=np.asarray(values,dtype='f8')
 if len(a)!=48 or not np.isfinite(a).all() or np.any(a<=0):raise ValueError(f'{name}: invalid steady-state timing series')
 series[name]=a/1e6
out=[]
for name in names:
 d=root/name;run=json.loads((d/'run.json').read_text(encoding='utf-8-sig'));cap=d/'capture';series={}
 for file,cols in {'timing.csv':['geometry_ns','resolve_ns'],'glass.csv':['raster_ns','resolve_ns','planar_ns'],'display.csv':['filmic_ns'],'visibility.csv':['visibility_ns'],'axis.csv':['assign_ns']}.items():
  rr=rows(cap/file);rr=[r for r in rr if 24<=int(r['frame'])<72]
  if len(rr)!=48:raise ValueError(f'{name}/{file}: incomplete frame window')
  for col in cols:add_pass(series,file+':'+col,[int(r[col]) for r in rr])
 emission=rows(cap/'emission.csv');emission=[r for r in emission if 24<=int(r['frame'])<72]
 modes={r.get('mode','separate') for r in emission}
 if modes=={'separate'}:add_pass(series,'emission.csv:raster_ns',[int(r['raster_ns']) for r in emission])
 elif modes!={'fused'} or any(int(r['raster_ns'])!=0 for r in emission):raise ValueError(f'{name}: invalid emission mode')
 if (cap/'queue_timing.csv').is_file():
  rr=rows(cap/'queue_timing.csv');rr=[r for r in rr if 24<=int(r['frame'])<72];add_pass(series,'queue_timing.csv:queue_ns',[int(r['queue_ns']) for r in rr])
 matrix=np.vstack(list(series.values()));sums=matrix.sum(0);med={k:float(np.median(v)) for k,v in series.items()}
 frame=rows(cap/'frame_timing.csv');frame=[r for r in frame if 24<=int(r['frame'])<72];gpu=np.array([int(r['gpu_ns'])/1e6 for r in frame])
 out.append({'name':name,'executable_sha256':run['input_sha256']['executable'],'steady_frames':len(sums),'pass_medians_ms':med,
  'sum_of_median_pass_durations_ms':float(sum(med.values())),'summed_pass_median_ms':float(np.median(sums)),
  'summed_pass_p99_ms':float(np.percentile(sums,99)),'summed_pass_max_ms':float(sums.max()),
  'frame_gpu_median_ms':float(np.median(gpu)),'frame_gpu_p99_ms':float(np.percentile(gpu,99))})
Path(root/'v56_perf_existing_capture_comparison.json').write_text(json.dumps(out,indent=2),encoding='utf-8');print(json.dumps(out,indent=2))
