"""Plot native CPU skin-frame OBJ output. Pillow is only a docs-tool dependency.
Usage: python tools/render_skin_deformation_reference.py <black_asset_inspect> <output.png>
The frames are not GPU/Blender renders: positions and triangles are produced by
the engine, and Blender evaluated points serve as the numerical comparison.
"""
from pathlib import Path
import math
import subprocess
import sys
from PIL import Image, ImageDraw, ImageFont

root=Path(__file__).resolve().parents[1]
source=root/"tests/assets/interchange_skin/blender_sleeve.glb"
reference=root/"tests/assets/interchange_skin/blender_sleeve_reference.txt"
tokens=iter(reference.read_text().split())
refs=[]
for _ in range(3):
    frame=int(next(tokens));count=int(next(tokens))
    refs.append((frame,[tuple(float(next(tokens)) for _ in range(3)) for _ in range(count)]))

def mesh_at(t):
    text=subprocess.check_output([sys.argv[1],"--skin-frame",str(source),"0",str(t)],text=True)
    verts=[];faces=[]
    for line in text.splitlines():
        fields=line.split()
        if not fields:continue
        if fields[0]=="v":verts.append(tuple(map(float,fields[1:4])))
        if fields[0]=="f":faces.append(tuple(int(v.split("/")[0])-1 for v in fields[1:4]))
    if not verts or not faces:raise RuntimeError("Empty engine output")
    return verts,faces

def dist(a,b):return math.sqrt(sum((x-y)**2 for x,y in zip(a,b)))
def proj(v):return (v[0]+.12*v[1],-v[2]+.12*v[1])
samples=[1/24,13/24,1.0416665]
results=[]
for t,(frame,reference_points) in zip(samples,refs):
    verts,faces=mesh_at(t)
    error=max(max(min(dist(v,r) for r in reference_points) for v in verts),
              max(min(dist(r,v) for v in verts) for r in reference_points))
    assert error<.002,(frame,error)
    results.append((frame,verts,faces,error))

im=Image.new("RGB",(1250,560),"#0d1620")
d=ImageDraw.Draw(im)
def font(size,bold=False):
    for name in (["segoeuib.ttf","arialbd.ttf","DejaVuSans-Bold.ttf"] if bold else ["segoeui.ttf","arial.ttf","DejaVuSans.ttf"]):
        try:return ImageFont.truetype(name,size)
        except OSError:pass
    return ImageFont.load_default()
d.text((24,20),"BLACK ENGINE  /  CPU SKELETAL DEFORMATION",font=font(29,True),fill="#eef7ff")
d.text((26,62),"Native GLB skin export  |  Same two-bone sleeve, three sampled poses",font=font(18),fill="#9ac8de")
allp=[proj(v) for _,vertices,_,_ in results for v in vertices]
lo=(min(v[0] for v in allp),min(v[1] for v in allp))
hi=(max(v[0] for v in allp),max(v[1] for v in allp))
scale=min(330/(hi[0]-lo[0]),310/(hi[1]-lo[1]))
for i,(frame,vertices,faces,error) in enumerate(results):
    x=20+i*412
    d.rounded_rectangle((x,104,x+398,509),radius=15,fill="#162633",outline="#395468",width=2)
    d.text((x+15,118),["REST / FRAME 1","MID / FRAME 13","BEND / FRAME 25"][i],font=font(18,True),fill="#ccedf9")
    def xy(v):
        a,b=proj(v)
        return x+199+(a-(lo[0]+hi[0])/2)*scale,324-(b-(lo[1]+hi[1])/2)*scale
    for face in sorted(faces,key=lambda f:sum(vertices[j][1] for j in f)/3):
        a,b,c=(vertices[j] for j in face)
        u=tuple(b[k]-a[k] for k in range(3));v=tuple(c[k]-a[k] for k in range(3))
        n=(u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0])
        length=math.sqrt(sum(t*t for t in n)) or 1
        shade=.35+.55*abs(n[1]/length)
        rgb=tuple(int(x*shade) for x in (185,219,239))
        d.polygon([xy(vertices[j]) for j in face],fill=rgb,outline="#40617c")
    d.text((x+15,475),f"Blender max nearest-point error: {error*1000000:.3f} um",font=font(14),fill="#83d7c3")
d.text((25,525),"Geometry plotted from black_asset_inspect --skin-frame; not a GPU render.  |  3 independent Blender reference frames.",font=font(16),fill="#a9bfce")
out=Path(sys.argv[2])
im.save(out)
for frame,vertices,faces,error in results:
    print(f"Frame {frame}: {len(vertices)} vertices, {len(faces)} triangles, symmetric max nearest-point error {error:.9g} m")
