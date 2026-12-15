import json,numpy as np
from pathlib import Path
from bvg_gi_contact_chart_audit import field_inputs
cap=Path('artifacts/visual_guardian/v54_chart50_current_candidate/capture');pa=json.loads(Path('artifacts/visual_guardian/v56_lfx010_011_contact_path_audit.json').read_text());ci=json.loads(Path('artifacts/visual_guardian/v56_lfx010_011_contact_input.json').read_text());c=np.fromfile(cap/'camera.raw','<f4').astype('f8').reshape(48,4);hdr=np.fromfile(cap/'plane3.raw','<f4').reshape(1080,1920,4);dep=np.fromfile(cap/'plane2.raw','<f4').reshape(1080,1920);f,params=field_inputs('artifacts/project-horizon/analysis/gi_quality_v31_operations_repaired/tight.field');origin,spacing,dims=params[:3];maskmap={tuple(q[k]):q['mask'] for q in ci['rows'] for k in ('pixel','outward_pixel')};rows=[]
for q in pa['rows']:
 if q['path']!='volume':continue
 w=np.array(q['world']);u=(w-origin)/spacing
 rows.append({'pixel':q['pixel'],'mask':maskmap.get(tuple(q['pixel'])),'world':w.tolist(),'grid_u':u.tolist(),'dims':dims.tolist(),'inside':bool(np.all(u>=-.03/spacing)&np.all(u<=dims-1+.03/spacing)),'sky_threshold':float(c[46,1]),'x_gt_sky':bool(w[0]>c[46,1]),'native_hdr':hdr[q['pixel'][1],q['pixel'][0]].tolist(),'depth':float(dep[q['pixel'][1],q['pixel'][0]])})
out={'camera46':c[46].tolist(),'origin':origin.tolist(),'spacing':spacing.tolist(),'dims':dims.tolist(),'rows':rows};Path('artifacts/visual_guardian/v56_lfx010_011_volume_scope.json').write_text(json.dumps(out,indent=2));print(json.dumps(out,indent=2))
