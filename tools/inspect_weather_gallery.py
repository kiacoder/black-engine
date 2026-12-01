"""Compare actual H3.6B-011 GPU PPM captures and build labeled PNG previews.

Requires Pillow only for image decoding/PNG output; never synthesizes scene pixels.
Run after both gallery CTests from the repository root.
"""
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw

root=Path(__file__).resolve().parents[1]/"build"/"Testing"/"WeatherCaptures"
names=("baseline","overlap","reversed","inside","above")
images={}
for api in ("d3d12","vulkan"):
    for name in names:
        path=root/f"{api}_{name}.ppm"
        with Image.open(path) as im:
            images[api,name]=im.convert("RGB")
        images[api,name].save(path.with_suffix(".png"))
    if ImageChops.difference(images[api,"overlap"],images[api,"reversed"]).getbbox():
        raise SystemExit(f"{api}: reversed-layer frame mismatch")
    changed=sum(sum(p)>6 for p in ImageChops.difference(
        images[api,"baseline"],images[api,"overlap"]).getdata())
    print(f"{api}: changed pixels (RGB L1>6)={changed}")
for name in names:
    d=ImageChops.difference(images["d3d12",name],images["vulkan",name])
    hist=d.histogram()
    count=d.width*d.height*3
    mae=sum((i%256)*n for i,n in enumerate(hist))/count
    maximum=max(max(channel) for channel in d.getextrema())
    print(f"{name}: cross-API RGB MAE={mae:.6f}, max={maximum}")
    # report rather than enforce cross-API tolerance until visually reviewed.
for api in ("d3d12","vulkan"):
    sheet=Image.new("RGB",(960,600),(24,28,35))
    draw=ImageDraw.Draw(sheet)
    for i,name in enumerate(("baseline","overlap","inside","above")):
        x=(i%2)*480
        y=(i//2)*300
        sheet.paste(images[api,name].resize((480,270),Image.Resampling.LANCZOS),(x,y+24))
        draw.text((x+8,y+5),f"{api.upper()}  |  {name}",fill="white")
    sheet.save(root/f"{api}_contact.png")
