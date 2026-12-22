'''Native PBR screenshot ledger. Does not fabricate frames or equalize colors.'''
from pathlib import Path
import sys
from PIL import Image,ImageChops,ImageDraw,ImageFont

def metrics(a,b):
    if a.size!=b.size:raise ValueError('capture size mismatch')
    bands=ImageChops.difference(a,b).split()
    n=a.width*a.height
    mean=sum(sum(i*c for i,c in enumerate(x.histogram())) for x in bands)/(n*3)
    maximum=ImageChops.lighter(ImageChops.lighter(bands[0],bands[1]),bands[2]).histogram()
    return mean,n-maximum[0],sum(maximum[13:])/n,max(i for i,v in enumerate(maximum) if v)

def main(root,out):
    cases=[('locomotion','Authored walker, runtime Run pose'),
           ('eight','Textured 8-influence glTF and morph'),
           ('fbx-rig','Blender FBX rig, mapped material + 2 morphs'),
           ('fbx-morph','Blender standalone FBX morph'),
           ('quantized','KHR_mesh_quantization skin and morph')]
    w,h=480,320
    board=Image.new('RGB',(w*2+32,len(cases)*(h+32)+64),(13,20,30))
    draw=ImageDraw.Draw(board)
    title=ImageFont.load_default(size=18);small=ImageFont.load_default(size=14)
    draw.text((16,12),'BLACK ENGINE BATCH 8 | ACTUAL NATIVE SCENE PBR',fill='white',font=title)
    draw.text((16,36),'CPU deformed Scene',fill='#bdcedc',font=small)
    draw.text((w+20,36),'GPU compute-to-PBR Scene',fill='#70e2ff',font=small)
    for backend in ('vulkan','d3d12'):
        for row,(case,label) in enumerate(cases):
            for index in range(3):
                images=[Image.open(root/f'{backend}-{mode}-{case}'/f'pose-{index}.ppm').convert('RGB') for mode in ('cpu-skin','gpu-skin')]
                mean,changed,large,worst=metrics(*images)
                print(f'{backend} {case} {index} mean_abs={mean:.6f} changed_pixels={changed} frac_gt12={large:.6f} max={worst}')
                if mean>=1.0 or large>=.02:raise ValueError(f'Native PBR comparison exceeds image tolerance: {backend} {case} {index}')
                if backend=='vulkan' and index==1:
                    y=64+row*(h+32)
                    for col,im in enumerate(images):
                        board.paste(im.resize((w,h),Image.Resampling.LANCZOS),(16+w*col,y))
                    draw.text((16,y+h+4),f'{label} | mean RGB abs: {mean:.4f}',font=small,fill='white')
    board.save(out,optimize=True)
if __name__=='__main__':
    if len(sys.argv)!=3:raise SystemExit('usage: render_animation_batch8_evidence.py <proof-dir> <montage.png>')
    main(Path(sys.argv[1]),Path(sys.argv[2]))
