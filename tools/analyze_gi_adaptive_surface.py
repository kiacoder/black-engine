from pathlib import Path
import json,numpy as np
from PIL import Image,ImageDraw
root=Path(__file__).resolve().parents[1]/"artifacts/project-horizon/analysis"
p=root/"v84_gi_adaptive";old=root/"v83_gi_surface"
rows={}
def load(path):return np.asarray(Image.open(path),dtype=np.int16)
for api in ("vulkan","d3d12"):
    img=load(p/(api+"_adaptive128.ppm"));oracle=load(p/(api+"_oracle.png"));truth=load(old/(api+"_dense.ppm"))
    assert np.abs(img-oracle).max()<=1
    assert not load(p/(api+"_metal128.ppm")).any()
    diff=np.abs(img-truth)
    rows[api]=dict(oracle_max=int(np.abs(img-oracle).max()),mae=float(diff.mean()),max=int(diff.max()),changed=int(np.count_nonzero(np.any(diff,axis=2))),over2=int(np.count_nonzero(np.any(diff>2,axis=2))),dark_to_light=int(np.count_nonzero((truth.max(axis=2)==0)&(img.max(axis=2)>0))),light_to_dark=int(np.count_nonzero((truth.max(axis=2)>0)&(img.max(axis=2)==0))))
for tag in ("adaptive128","metal128","adaptive1024"):
    a=load(p/("vulkan_"+tag+".ppm"));b=load(p/("d3d12_"+tag+".ppm"));e=np.abs(a-b)
    rows["cross_"+tag]=dict(max=int(e.max()),changed=int(np.count_nonzero(np.any(e,axis=2))),mae=float(e.mean()))
print(json.dumps(rows,indent=2));(p/"metrics.json").write_text(json.dumps(rows,indent=2))
sheet=Image.new("RGB",(768,560),(24,29,36));draw=ImageDraw.Draw(sheet)
for j,api in enumerate(("vulkan","d3d12")):
    for i,(name,path) in enumerate([("dense exact",old/(api+"_dense.ppm")),("v83 guarded",old/(api+"_guard128.ppm")),("v84 adaptive",p/(api+"_adaptive128.ppm"))]):
        x,y=i*256,j*280;sheet.paste(Image.open(path).resize((256,256),Image.Resampling.NEAREST),(x,y));draw.text((x+5,y+260),api+" "+name,fill="white")
sheet.save(p/"comparison.png")
