'''Create a reproducible cross-backend visual proof from a successful scene package verification.
Inputs are real native PPM readbacks, never generated mockups.
'''
from pathlib import Path
import argparse, hashlib, json
from PIL import Image, ImageChops, ImageStat, ImageDraw

def compare(left,right):
    a=Image.open(left).convert('RGB'); b=Image.open(right).convert('RGB')
    if a.size!=b.size: raise ValueError(f'Capture dimension mismatch: {left} vs {right}')
    d=ImageChops.difference(a,b)
    raw=d.tobytes()
    return dict(pixels=a.width*a.height,different_pixels=sum(bool(r or g or b) for r,g,b in zip(raw[0::3],raw[1::3],raw[2::3])),
                rgb_mean_abs=sum(ImageStat.Stat(d).mean)/3,rgb_peak_abs=max(v[1] for v in d.getextrema()),
                left_sha256=hashlib.sha256(left.read_bytes()).hexdigest(),
                right_sha256=hashlib.sha256(right.read_bytes()).hexdigest())

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('proof',type=Path);p.add_argument('output',type=Path)
    p.add_argument('--case',action='append',required=True,help='Character asset basename, without .bchar')
    a=p.parse_args()
    checks=json.loads((a.proof/'results.json').read_text(encoding='utf-8'))
    if not checks or not all(c['passed'] for c in checks):
        raise SystemExit('Package verification must fully pass before creating visual evidence')
    passed={c['case'] for c in checks}
    cases=list(dict.fromkeys(a.case))
    canvas=Image.new('RGB',(1280,48+390*len(cases)),(13,20,29)); draw=ImageDraw.Draw(canvas)
    draw.text((18,15),'BLACK ENGINE | BLENDER SOURCE-TO-COOKED | NATIVE CAPTURE COMPARISON',fill=(236,244,249))
    metrics=[]
    for i,name in enumerate(cases):
        if not name or Path(name).name!=name: raise ValueError('Expected simple asset basename')
        labels=[f'{backend}-{mode}-{name}' for backend in ('vulkan','d3d12') for mode in ('cpu-skin','gpu-skin')]
        if not set(labels)<=passed: raise ValueError(f'Missing qualified cases for {name}')
        paths={label:a.proof/label/'pose-1.ppm' for label in labels}
        row={'case':name,'comparisons':{},
             'temporal':{label:compare(a.proof/label/'pose-0.ppm',a.proof/label/'pose-2.ppm') for label in labels}}
        for label,left,right in [('vulkan_cpu_gpu',0,1),('d3d12_cpu_gpu',2,3),('cpu_cross_api',0,2),('gpu_cross_api',1,3)]:
            row['comparisons'][label]=compare(paths[labels[left]],paths[labels[right]])
        metrics.append(row)
        y=48+i*390
        draw.text((18,y+4),name+' | midpoint | actual native readbacks',fill=(235,244,250))
        for j,label in enumerate(labels):
            x=320*j; img=Image.open(paths[label]).convert('RGB'); img.thumbnail((310,300),Image.Resampling.LANCZOS)
            draw.text((x+10,y+28),label.removesuffix('-'+name),fill=(156,216,239))
            canvas.paste(img,(x+5,y+47))
        draw.text((18,y+268),'CPU/GPU mean RGB error (0..255): Vulkan %.7f | D3D12 %.7f | GPU cross-API %.7f' %
                  (row['comparisons']['vulkan_cpu_gpu']['rgb_mean_abs'],row['comparisons']['d3d12_cpu_gpu']['rgb_mean_abs'],row['comparisons']['gpu_cross_api']['rgb_mean_abs']),fill=(235,244,250))
        draw.text((18,y+291),'GPU cross-API differing pixels: %s / %s; peak channel %s' %
                  (row['comparisons']['gpu_cross_api']['different_pixels'],row['comparisons']['gpu_cross_api']['pixels'],row['comparisons']['gpu_cross_api']['rgb_peak_abs']),fill=(182,205,224))
    a.output.parent.mkdir(exist_ok=True,parents=True)
    canvas.save(a.output,quality=92,optimize=True)
    a.output.with_suffix('.json').write_text(json.dumps(metrics,indent=2)+'\n',encoding='utf-8')
    print(f'Generated {len(metrics)} real four-way native capture comparisons')
if __name__=='__main__':main()
