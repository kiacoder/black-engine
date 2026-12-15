import json
from pathlib import Path
import numpy as np
from PIL import Image
root=Path('artifacts/visual_guardian');new=root/'v56_queue_chart50_quality_r3';old=root/'v54_chart50_current_candidate_quality'
rn=json.loads((new/'report.json').read_text(encoding='utf-8-sig'));ro=json.loads((old/'report.json').read_text(encoding='utf-8-sig'))
def masks(report,folder):
 out={}
 for q in report['checks']:
  n=q.get('diagnostic_mask')
  if n:out[q['id']]=np.asarray(Image.open(folder/n).convert('L'))>0
 return out
nm=masks(rn,new);om=masks(ro,old)
summary={'new_report':{'passed':rn['passed'],'failed':rn['failed'],'checks':len(rn['checks'])},'old_report':{'passed':ro['passed'],'failed':ro['failed'],'checks':len(ro['checks'])},'mask_counts':{k:int(v.sum()) for k,v in nm.items()},'old_mask_exact_match':{},'new_mask_overlap':{}}
for k,v in nm.items():
 if k in om:summary['old_mask_exact_match'][k]={'same_pixels':bool(np.array_equal(v,om[k])),'new_count':int(v.sum()),'old_count':int(om[k].sum()),'intersection':int((v&om[k]).sum())}
for new_id in ('BVG-LFX-010','BVG-LFX-011'):
 v=nm[new_id];summary['new_mask_overlap'][new_id]={}
 for k,u in nm.items():
  if k==new_id:continue
  inter=int((v&u).sum())
  if inter:summary['new_mask_overlap'][new_id][k]={'intersection':inter,'pct_new':inter/max(1,int(v.sum())),'pct_other':inter/max(1,int(u.sum()))}
summary['new_pair_intersection']=int((nm['BVG-LFX-010']&nm['BVG-LFX-011']).sum())
Path(root/'v56_lfx_mask_overlap_summary.json').write_text(json.dumps(summary,indent=2),encoding='utf-8');print(json.dumps(summary,indent=2))
