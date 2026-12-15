import json,numpy as np
from pathlib import Path
p=Path('artifacts/visual_guardian/v56_lfx004_chroma_audit.json');d=json.loads(p.read_text());rows=[r for r in d['rows'] if r.get('reproduced')]
def cos(a,b):
 a=np.asarray(a,dtype='f8');b=np.asarray(b,dtype='f8');den=np.linalg.norm(a)*np.linalg.norm(b);return float(a@b/den) if den else None
for r in rows:
 r['cos_direct']=cos(r['full_high_side_delta_rgb_log'],r['direct_high_side_delta_rgb_log'])
 r['cos_gi']=cos(r['full_high_side_delta_rgb_log'],r['gi_high_side_delta_rgb_log'])
summary={'n':len(rows),'full_score_median':float(np.median([r['full_score'] for r in rows])),'full_score_p95':float(np.percentile([r['full_score'] for r in rows],95)),'direct_score_median':float(np.median([r['direct_score'] for r in rows])),'direct_score_p95':float(np.percentile([r['direct_score'] for r in rows],95)),'gi_score_median':float(np.median([r['gi_residual_score'] for r in rows])),'gi_score_p95':float(np.percentile([r['gi_residual_score'] for r in rows],95)),'mean_cos_direct':float(np.mean([r['cos_direct'] for r in rows if r['cos_direct'] is not None])),'mean_cos_gi':float(np.mean([r['cos_gi'] for r in rows if r['cos_gi'] is not None])),'top':sorted([{k:r[k] for k in ('pixel','full_score','direct_score','gi_residual_score','cos_direct','cos_gi','full_high_side_delta_rgb_log','direct_high_side_delta_rgb_log','gi_high_side_delta_rgb_log','gi_rgb')} for r in rows],key=lambda q:q['full_score'],reverse=True)[:12]}
Path('artifacts/visual_guardian/v56_lfx004_chroma_summary.json').write_text(json.dumps(summary,indent=2),encoding='utf-8');print(json.dumps(summary,indent=2))
