"""Assemble actual native skin-preview readback frames (no rerender).
Usage: python tools/render_skin_live_comparison.py <proof-directory> <output.png>
Proof dirs are <vulkan|d3d12>-<sleeve|fbx|walker>-<cpu-skin|gpu-skin>.
"""
import sys
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont,ImageChops
out=Path(sys.argv[1])
def load(folder,i):return Image.open(out/folder/f"pose-{i}.ppm").convert("RGB")
for api in ["vulkan","d3d12"]:
    for asset in ["sleeve","fbx","walker"]:
        for i in range(3):
            a,b=load(f"{api}-{asset}-cpu-skin",i),load(f"{api}-{asset}-gpu-skin",i)
            diff=ImageChops.difference(a,b)
            pixels=sum(1 for pix in diff.getdata() if pix!=(0,0,0))
            print(api,asset,i,"changed_pixels",pixels,"max_channel",max(x[1] for x in diff.getextrema()))
im=Image.new("RGB",(1400,800),"#0c1520")
d=ImageDraw.Draw(im)
def font(size,bold=False):
    for name in (["segoeuib.ttf","DejaVuSans-Bold.ttf"] if bold else ["segoeui.ttf","DejaVuSans.ttf"]):
        try:return ImageFont.truetype(name,size)
        except OSError:pass
    return ImageFont.load_default()
d.text((24,16),"BLACK ENGINE | LIVE GPU SKIN PLAYBACK",font=font(30,True),fill="#e8f4ff")
d.text((25,57),"Native renderer readback, GPU compute skinning with CPU-oracle verification",font=font(18),fill="#9fc9dd")
for row,(folder,label,titles) in enumerate([
    ("vulkan-walker-gpu-skin","VULKAN | GLB eleven-joint walker",["START","OPPOSITE STRIDE","LOOP END"]),
    ("d3d12-fbx-gpu-skin","DIRECT3D 12 | FBX weighted ribbon",["START","MIDPOINT","END"])]):
    y=102+row*332
    d.text((25,y),label,font=font(20,True),fill="#b9e8f2")
    for i,title in enumerate(titles):
        x=25+i*454
        frame=load(folder,i)
        frame.thumbnail((436,290),Image.Resampling.LANCZOS)
        im.paste(frame,(x,y+30))
        d.rectangle((x,y+30,x+frame.width-1,y+30+frame.height-1),outline="#435d73",width=2)
        d.text((x+10,y+38),title,font=font(17,True),fill="#ffffff",stroke_width=1,stroke_fill="#0a141e")
d.text((25,774),"RTX 4060 Laptop GPU | 31 sampled poses per run | synchronous compute readback + raster reupload | flat diagnostic shading",font=font(15),fill="#adbfce")
im.save(sys.argv[2])
