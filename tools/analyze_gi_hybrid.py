"""Compare hybrid visibility with exact BVH receiver and prior filtered cache."""
from pathlib import Path
import numpy as np,json
from PIL import Image,ImageDraw
root=Path(__file__).resolve().parents[1]/"artifacts/project-horizon/analysis"
folder=root/"v82_gi_hybrid"
base=np.fromfile(root/"v80_gi_scene/vulkan.bin",dtype=np.uint32).reshape(-1,24)
bf=base.view(np.float32);b=bf[:,12:15];bc=bf[:,7];rows=[]
for file in sorted(folder.glob("*.bin")):
    x=np.fromfile(file,dtype=np.uint32).reshape(-1,24);f=x.view(np.float32);v=f[:,12:15];c=f[:,7]
    err=np.abs(v-b);fallback=int(x[:,18].sum());fast=int(x[:,19].sum())
    rows.append(dict(name=file.stem,mae=float(err.mean()),rmse=float(np.sqrt(np.mean(err**2))),max=float(err.max()),
        brighter_005=int(np.count_nonzero(np.max(v-b,axis=1)>.05)),darker_005=int(np.count_nonzero(np.max(b-v,axis=1)>.05)),
        coverage_over=int(np.count_nonzero(c>bc+1e-5)),coverage_under=int(np.count_nonzero(c<bc-1e-5)),
        zero_to_positive=int(np.count_nonzero((bc==0)&(c>0))),positive_to_zero=int(np.count_nonzero((bc>0)&(c==0))),
        exact_counts=int(np.count_nonzero((x[:,11]==base[:,11])&(x[:,15]==base[:,15]))),
        fallback=fallback,fast=fast,nodes=int(x[:,16].sum()),triangles=int(x[:,17].sum()),
        rgb8_changed=int(np.count_nonzero(np.any(np.asarray(Image.open(file.with_suffix(".ppm")))!=np.asarray(Image.open(root/"v80_gi_scene/vulkan.ppm")),axis=2)))))
print(json.dumps(rows,indent=2))
(folder/"metrics.json").write_text(json.dumps(rows,indent=2))
names=["Exact BVH","v81 filtered cache"]+[r["name"] for r in rows]
images=[Image.open(root/"v80_gi_scene/vulkan.ppm"),Image.open(root/"v81_gi_visibility_retry/vulkan_64_1.ppm")]+[Image.open(folder/(r["name"]+".ppm")) for r in rows]
sheet=Image.new("RGB",(3*256,((len(images)+2)//3)*280),(24,29,36));d=ImageDraw.Draw(sheet)
for i,(n,img) in enumerate(zip(names,images)):
    x,y=i%3*256,i//3*280
    sheet.paste(img.resize((256,256),Image.Resampling.NEAREST),(x,y));d.text((x+5,y+260),n,fill="white")
sheet.save(folder/"comparison.png")
