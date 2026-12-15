import json
from pathlib import Path
paths=['artifacts/visual_guardian/v54_chart50_current_candidate_quality/report.json','artifacts/visual_guardian/v56_queue_chart50_quality_r3/report.json']
for p in paths:
 d=json.loads(Path(p).read_text(encoding='utf-8-sig'));failed=[x for x in d['checks'] if x['status']=='FAIL']
 print('\nREPORT',p,'profile',d.get('profile'),'passed',d['passed'],'failed',d['failed'],'checks',len(d['checks']))
 for x in failed:print('FAIL',x['id'],x['stage'],'measured=',x.get('measured'),'requirement=',x.get('requirement'),'affected=',x.get('affected_pixels'))
 for x in d['checks']:
  if x['id'].startswith('BVG-PERF-'):print('PERF',x['id'],x['status'],x.get('measured'),x.get('requirement'))
