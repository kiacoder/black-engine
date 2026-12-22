'''Create a real CPU/GPU capture comparison from completed package proof.'''
from pathlib import Path
import argparse,json
from PIL import Image,ImageChops,ImageStat,ImageDraw

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('proof',type=Path);parser.add_argument('output',type=Path)
    args=parser.parse_args()
    checks=json.loads((args.proof/'results.json').read_text(encoding='utf-8'))
    if len(checks)!=58 or not all(c['passed'] for c in checks):
        raise SystemExit('Not a fully passing Batch 10 package proof')
    cases=[('fox','Khronos Fox animated GLB'),('rig-editor','Eight-weight rig authoring'),
           ('editor','Face / authored clip blend'),('fbx_mixed','FBX mixed skinned + rigid'),
           ('obj_mtl','OBJ / MTL'),('texture_transform','glTF texture transform')]
    canvas=Image.new('RGB',(960,45+330*len(cases)),(12,18,28))
    d=ImageDraw.Draw(canvas);d.text((16,12),'BATCH 10 | NATIVE CPU VS GPU | VULKAN',fill=(235,244,249))
    metrics=[]
    for i,(case,label) in enumerate(cases):
        a,b=[Image.open(args.proof/(f'vulkan-{mode}-skin-{case}')/'pose-1.ppm').convert('RGB') for mode in ('cpu','gpu')]
        diff=ImageChops.difference(a,b)
        average=sum(ImageStat.Stat(diff).mean)/3;maximum=max(x[1] for x in diff.getextrema())
        metrics.append({'case':case,'mean_abs_rgb_0_255':average,'max_channel':maximum})
        y=45+i*330
        d.text((12,y+5),f'{label} | mean abs RGB {average:.5f}/255, max {maximum}',fill=(230,240,250))
        d.text((12,y+23),'CPU skin',fill=(145,205,225));d.text((492,y+23),'GPU skin',fill=(145,205,225))
        for j,img in enumerate((a,b)):
            img.thumbnail((468,286),Image.Resampling.LANCZOS)
            canvas.paste(img,(6+480*j,y+38))
    args.output.parent.mkdir(exist_ok=True,parents=True)
    canvas.save(args.output,quality=92,optimize=True)
    args.output.with_suffix('.json').write_text(json.dumps(metrics,indent=2)+'\n',encoding='utf-8')
    for m in metrics:print(m)
if __name__=='__main__':main()
