import argparse,json,sys,os
from pathlib import Path
HERE=Path(__file__).resolve().parent
ROOT=HERE.parent
os.chdir(ROOT)
sys.path.insert(0,str(HERE))
from bvg_shadow_geometry import evaluate
p=argparse.ArgumentParser();p.add_argument('--report',type=Path,required=True);p.add_argument('--root',type=Path,required=True);p.add_argument('--manifest',type=Path,required=True);p.add_argument('--samples',type=int,default=24);p.add_argument('--output',type=Path,required=True);a=p.parse_args()
r=evaluate(a.report,a.root,a.manifest,samples=a.samples)
a.output.write_text(json.dumps(r,indent=2,allow_nan=False),encoding='utf-8')
print(json.dumps({k:v for k,v in r.items() if k!='rows'},indent=2),flush=True)
raise SystemExit(0 if r['passed'] else 2)
