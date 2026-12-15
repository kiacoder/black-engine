import json
from pathlib import Path
p=Path('artifacts/visual_guardian/v56_lfx_shadow_geometry_12_current.json');d=json.loads(p.read_text())
rows=[r for r in d['rows'] if r['classification']!='match']
out={'sampled_pixels':d['sampled_pixels'],'unique_texels':d['unique_texels'],'counts':d['counts'],'counts_by_mask':d['counts_by_mask'],'nonmatches':rows}
Path('artifacts/visual_guardian/v56_lfx_shadow_geometry_12_current_summary.json').write_text(json.dumps(out,indent=2),encoding='utf-8')
print(json.dumps(out,indent=2),flush=True)
