"""Native static cache PBR render comparison from Batch 23 emitted/control GLBs.
Invoke after usd_uv_transform_tests.py --output <glb folder>; no new build.
"""
import argparse,hashlib,json,shutil,subprocess
from pathlib import Path
from PIL import Image,ImageChops,ImageDraw
def run(args):
    p=subprocess.run([str(x) for x in args],capture_output=True,text=True,timeout=60)
    assert p.returncode==0,(args,p.returncode,p.stdout,p.stderr)
    return p.stdout+p.stderr
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def main():
    q=argparse.ArgumentParser(description=__doc__)
    q.add_argument("--glbs",type=Path,required=True);q.add_argument("--cache",type=Path,required=True);q.add_argument("--preview",type=Path,required=True);q.add_argument("--output",type=Path,required=True)
    a=q.parse_args();a.output.mkdir(exist_ok=False,parents=True)
    result={};sheet=Image.new("RGB",(960,6*250),(16,19,24));d=ImageDraw.Draw(sheet);row=0
    for name in ("AxisAligned","FreeRotation","PartitionedCharts"):
        paths={}
        for lane in ("graph","control"):
            f=a.output/(name+"-"+lane);f.mkdir()
            glb=f/"frame.glb";shutil.copy2(a.glbs/(name+("-control" if lane=="control" else "")+".glb"),glb)
            seq=f/"sequence.tsv";seq.write_text("BLACK_GEOMETRY_CACHE_V1\nexplicit\n0\tframe.glb\n",encoding="ascii")
            cache=f/"asset.bgcache";log=run([a.cache,"pack",seq,cache]);glb.unlink();seq.unlink()
            log+=run([a.cache,"play",cache]);paths[lane]=cache
            (f/"cook.log").write_text(log)
        comparisons={}
        for backend in ("vulkan","d3d12"):
            images=[];hashes=[];logs=[]
            for lane,cache in paths.items():
                dest=cache.parent/backend
                log=run([a.preview,cache,"--"+backend,"--verify",dest])
                assert "NATIVE_CACHE_RENDER PASS" in log,log
                (cache.parent/(backend+".log")).write_text(log)
                capture=dest/"sample-0.ppm";hashes.append(sha(capture));images.append(Image.open(capture).convert("RGB"));logs.append(log)
            diff=ImageChops.difference(*images);values=list(diff.get_flattened_data());changed=sum(x!=(0,0,0) for x in values);maximum=max(max(x) for x in values)
            assert maximum<=2 and (name=="FreeRotation" or changed==0),(name,backend,changed,maximum)
            comparisons[backend]={"image_sha256":hashes,"changed_pixels":changed,"max_channel_delta":maximum}
            d.text((7,row*250+5),name+" / "+backend.upper()+" / graph | direct authored | difference",fill="white")
            for j,image in enumerate((*images,diff)):
                im=image.copy();im.thumbnail((310,220));sheet.paste(im,(j*320+5,row*250+25))
            row+=1
        result[name]={"cache_sha256":{k:sha(v) for k,v in paths.items()},"render_comparison":comparisons}
        print("PASS",name,json.dumps(result[name]),flush=True)
    sheet.save(a.output/"comparison.jpg",quality=95,optimize=True)
    (a.output/"gpu-results.json").write_text(json.dumps(result,indent=2))
if __name__=="__main__":main()
