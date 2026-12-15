import json
from pathlib import Path
paths=['artifacts/visual_guardian/v54_lfx_shadow_geometry_64.json','artifacts/visual_guardian/v54_chart50_lfx_shadow_geometry_24_per_mask.json','artifacts/visual_guardian/v56_lfx_shadow_geometry_12_current.json']
for p in paths:
 d=json.loads(Path(p).read_text());bad=[r for r in d['rows'] if r['classification']!='match']
 print(p,'sampled_pixels',d['sampled_pixels'],'unique_texels',d['unique_texels'],'counts',d['counts'])
 for r in bad:print('NONMATCH',r['mask'],r['pixel'],r['light'],r['face'],r['sample'],r['texel'],r['classification'],r['hit'])
