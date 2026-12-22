"""Create actual native Alembic stream/visibility capture comparison, no mock art."""
from pathlib import Path
import argparse,hashlib,json
from PIL import Image,ImageChops,ImageStat,ImageDraw

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("proof",type=Path);p.add_argument("output",type=Path)
    p.add_argument("--case",default="alembic-empty-visibility")
    a=p.parse_args()
    checks=json.loads((a.proof/"results.json").read_text())
    assert all(c["passed"] for c in checks)
    dirs=[a.proof/(api+"-"+a.case) for api in ("vulkan","d3d12")]
    paths=sorted(dirs[0].glob("sample-*.ppm"),key=lambda x:int(x.stem.split("-")[-1]))
    assert len(paths)>=3 and [p.name for p in paths]==[p.name for p in sorted(dirs[1].glob("sample-*.ppm"),key=lambda x:int(x.stem.split("-")[-1]))]
    labels=[p.name for p in paths]
    canvas=Image.new("RGB",(960,45+len(labels)*340),(12,18,26)); draw=ImageDraw.Draw(canvas)
    draw.text((14,12),"BLACK ENGINE | ALEMBIC VISIBILITY | STREAMED NATIVE VULKAN / D3D12",fill=(235,244,249))
    metrics=[]
    for i,filename in enumerate(labels):
        a0=Image.open(dirs[0]/filename).convert("RGB");b0=Image.open(dirs[1]/filename).convert("RGB")
        assert a0.size==b0.size
        d=ImageChops.difference(a0,b0);raw=d.tobytes()
        row={"capture":filename,"pixels":a0.width*a0.height,
             "different_pixels":sum(bool(r or g or b) for r,g,b in zip(raw[0::3],raw[1::3],raw[2::3])),
             "mean_abs_rgb_0_255":sum(ImageStat.Stat(d).mean)/3,"peak_channel":max(x[1] for x in d.getextrema()),
             "vulkan_sha256":hashlib.sha256((dirs[0]/filename).read_bytes()).hexdigest(),
             "d3d12_sha256":hashlib.sha256((dirs[1]/filename).read_bytes()).hexdigest()}
        metrics.append(row)
        y=45+i*340
        draw.text((12,y+4),f"{filename} | different pixels {row['different_pixels']}/{row['pixels']}, peak {row['peak_channel']}",fill=(235,244,249))
        for j,(im,label) in enumerate(((a0,"Vulkan streaming"),(b0,"D3D12 streaming"))):
            draw.text((12+j*480,y+24),label,fill=(147,216,238))
            im.thumbnail((468,286),Image.Resampling.LANCZOS);canvas.paste(im,(6+j*480,y+43))
    a.output.parent.mkdir(exist_ok=True,parents=True)
    canvas.save(a.output,quality=92,optimize=True)
    a.output.with_suffix(".json").write_text(json.dumps(metrics,indent=2)+"\n",encoding="utf-8")
    print(metrics)
if __name__=="__main__":main()
