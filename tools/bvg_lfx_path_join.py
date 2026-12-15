"""Join contact masks to the complete oriented/triangle/chart/volume dispatch audit."""
import argparse,json,hashlib
from pathlib import Path
from collections import defaultdict,Counter
p=argparse.ArgumentParser();p.add_argument('--contacts',type=Path,required=True);p.add_argument('--paths',type=Path,required=True);p.add_argument('--volume',type=Path,required=True);p.add_argument('--attribution',type=Path,required=True);p.add_argument('--output',type=Path,required=True);a=p.parse_args()
c=json.loads(a.contacts.read_text());pmap={tuple(r['pixel']):r for r in json.loads(a.paths.read_text())['rows']};vmap={tuple(r['pixel']):r for r in json.loads(a.volume.read_text())['rows']};att=json.loads(a.attribution.read_text())
groups=defaultdict(set)
for pair in c['rows']:
    m=pair['mask']
    for key in ('pixel','outward_pixel'):
        q=tuple(pair[key])
        if q in pmap:groups[m].add(q)
out=[]
for m,data in sorted(att['masks'].items()):
    rows=[pmap[q] for q in groups.get(m,set())]
    counts=Counter(r['path'] for r in rows)
    verr=[vmap[tuple(r['pixel'])]['scaled_error'] for r in rows if r['path']=='volume' and tuple(r['pixel']) in vmap]
    echart=[r['scaled_error'] for r in rows if r['path'] in ('chart','triangle','oriented') and r.get('scaled_error') is not None]
    dc=data.get('counts',{})
    out.append({'mask':m,'mask_pixels':data['pixels'],'direct_dominated':dc.get('direct_dominated'),'gi_dominated':dc.get('gi_dominated'),'mixed':dc.get('mixed'),'contact_pixels':len(rows),'dispatch_counts':{k:int(counts.get(k,0)) for k in ('oriented','triangle','chart','volume')},'volume_witnesses':len(verr),'volume_max_error':max(verr) if verr else None,'nonvolume_max_error':max(echart) if echart else None})
report={'contact_unique_pixels':len(pmap),'volume_unique_pixels':len(vmap),'mask_path_join':out,'contacts_sha256':hashlib.sha256(a.contacts.read_bytes()).hexdigest(),'path_audit_sha256':hashlib.sha256(a.paths.read_bytes()).hexdigest(),'volume_report_sha256':hashlib.sha256(a.volume.read_bytes()).hexdigest(),'attribution_sha256':hashlib.sha256(a.attribution.read_bytes()).hexdigest()}
a.output.write_text(json.dumps(report,indent=2,allow_nan=False),encoding='utf-8');print(json.dumps(report,indent=2),flush=True)
