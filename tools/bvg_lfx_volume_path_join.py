"""Join validated V55 volume-path witnesses to V54 LFX masks and attribution."""
import argparse,json
from pathlib import Path
import numpy as np
p=argparse.ArgumentParser();p.add_argument('--volume',type=Path,required=True);p.add_argument('--attribution',type=Path,required=True);p.add_argument('--output',type=Path,required=True);a=p.parse_args()
v=json.loads(a.volume.read_text());att=json.loads(a.attribution.read_text())
groups={}
for row in v['rows']:
    for mask in row.get('masks',[]):groups.setdefault(mask,[]).append(row)
out=[]
for mask,data in sorted(att['masks'].items()):
    rows=groups.get(mask,[]);errs=np.array([r['scaled_error'] for r in rows],dtype=float);counts=data.get('counts',{})
    out.append({'mask':mask,'mask_pixels':data['pixels'],'direct_dominated':counts.get('direct_dominated'),'gi_dominated':counts.get('gi_dominated'),'mixed':counts.get('mixed'),'chroma_witness':data.get('chroma'),'volume_witnesses':len(rows),'volume_max_error':float(errs.max()) if len(errs) else None,'volume_p95_error':float(np.percentile(errs,95)) if len(errs) else None,'volume_zero_actual':sum(bool(np.all(np.asarray(r['actual_gi'])==0)) for r in rows),'volume_zero_predicted':sum(bool(np.all(np.asarray(r['predicted_gi'])==0)) for r in rows),'volume_node_visits':sum(int(r['node_visits']) for r in rows),'volume_triangle_tests':sum(int(r['triangle_tests']) for r in rows)} )
report={'scope':'Join only; no mask is cleared by attribution or sampled GI replay.','volume_report_sha256':__import__('hashlib').sha256(a.volume.read_bytes()).hexdigest(),'attribution_sha256':__import__('hashlib').sha256(a.attribution.read_bytes()).hexdigest(),'volume_witnesses':len(v['rows']),'masks':out}
a.output.write_text(json.dumps(report,indent=2,allow_nan=False),encoding='utf-8')
print(json.dumps(report,indent=2),flush=True)
