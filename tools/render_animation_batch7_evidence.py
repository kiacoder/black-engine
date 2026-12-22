'''Arrange untouched native PPM readbacks and measure foreground overlap.
No generated images or synthetic visual data; only resizing for the montage.'''
from pathlib import Path
import sys
from PIL import Image, ImageChops, ImageDraw, ImageFont

def mask(im):
    background=Image.new('RGB',im.size,im.getpixel((0,0)))
    r,g,b=ImageChops.difference(im,background).split()
    return ImageChops.lighter(ImageChops.lighter(r,g),b).point(lambda n:255 if n>7 else 0)

def count(im):
    return im.histogram()[255]

def compare(a,b):
    x,y=mask(a),mask(b)
    both=count(ImageChops.darker(x,y))
    either=count(ImageChops.lighter(x,y))
    return both/max(1,either),count(x),count(y)

def main(root,output):
    cases=[('transitions','Idle / Walk / Run (Run pose)'),
           ('blender_face.glb','Combined Blender face and skeleton'),
           ('face.gltf','Standalone morph geometry'),
           ('crowd32','32 independently phased walkers')]
    w,h=480,320
    board=Image.new('RGB',(w*2+32,len(cases)*(h+34)+64),(13,20,30))
    draw=ImageDraw.Draw(board)
    font=ImageFont.load_default(size=18)
    small=ImageFont.load_default(size=14)
    draw.text((16,12),'BLACK ENGINE BATCH 7  |  ACTUAL VULKAN NATIVE READBACKS',fill='white',font=font)
    draw.text((16,36),'CPU snapshot path',fill='#bdcedc',font=small)
    draw.text((w+20,36),'GPU-resident compute to vertex',fill='#70e2ff',font=small)
    for row,(case,label) in enumerate(cases):
        images=[Image.open(root/f'vulkan-{mode}-{case}'/'pose-1.ppm').convert('RGB') for mode in ('cpu-skin','gpu-skin')]
        iou,a,b=compare(*images)
        y=64+row*(h+34)
        for col,im in enumerate(images):
            board.paste(im.resize((w,h),Image.Resampling.LANCZOS),(16+col*w,y))
        draw.text((16,y+h+4),f'{label}  |  foreground overlap {iou:.3%}',fill='white',font=small)
        print('vulkan',case,f'IoU={iou:.6f}',f'pixels={a},{b}')
    # Independent D3D12 comparison; includes all three pose samples per case for diagnostics.
    for backend in ('vulkan','d3d12'):
        for case,_ in cases:
            for index in range(3):
                images=[Image.open(root/f'{backend}-{mode}-{case}'/f'pose-{index}.ppm').convert('RGB') for mode in ('cpu-skin','gpu-skin')]
                iou,a,b=compare(*images)
                print(backend,case,index,f'IoU={iou:.6f}',f'pixels={a},{b}')
                if iou < .995:raise RuntimeError(f'Native CPU/GPU orientation or silhouette mismatch: {backend} {case} {index} {iou}')
    board.save(output,optimize=True)

if __name__=='__main__':
    if len(sys.argv)!=3:raise SystemExit('usage: render_animation_batch7_evidence.py <proof-dir> <montage.png>')
    main(Path(sys.argv[1]),Path(sys.argv[2]))
