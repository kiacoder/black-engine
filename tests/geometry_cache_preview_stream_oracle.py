"""Real native Windows raster parity across eager/streamed v1 and visibility-v2.
No external source application or graphics mock required. Explicit graphics host
qualification, not a simulator or physical Linux GPU claim.
"""
import argparse,hashlib,json,subprocess
from pathlib import Path

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def ppm(path):
    with path.open("rb") as f:
        assert f.readline().strip()==b"P6"
        w,h=map(int,f.readline().split())
        assert f.readline().strip()==b"255"
        p=f.read()
    assert w>0 and h>0 and len(p)==w*h*3
    return w,h,p

def cmp(left,right):
    a=ppm(left);b=ppm(right)
    assert a[:2]==b[:2]
    return {"pixels":a[0]*a[1],"pixel_identical":a[2]==b[2],"sha256_a":sha(left),"sha256_b":sha(right)}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("preview","v1","v2","output"):
        p.add_argument("--"+name,type=Path,required=True)
    a=p.parse_args()
    for name in ("preview","v1","v2"):
        setattr(a,name,getattr(a,name).resolve(strict=True))
    a.output=a.output.resolve()
    a.output.mkdir(parents=True,exist_ok=False)
    results=[]
    for src,label in ((a.v1,"legacy-v1"),(a.v2,"visibility-v2")):
        dirs={}
        for api in ("vulkan","d3d12"):
            for mode in ("eager","stream"):
                name=f"{label}-{api}-{mode}"; out=a.output/name; dirs[(api,mode)]=out
                cmd=[str(a.preview),str(src),"--"+api,"--verify",str(out),"--expect-motion","--verify-all"]
                if mode=="stream":cmd.append("--stream")
                if label=="visibility-v2":cmd.append("--verify-visibility")
                proc=subprocess.run(cmd,capture_output=True,text=True,timeout=240)
                (a.output/(name+".log")).write_text(proc.stdout+proc.stderr,encoding="utf-8")
                assert proc.returncode==0 and "NATIVE_CACHE_RENDER PASS" in proc.stdout,(name,proc.stdout,proc.stderr)
                if mode=="stream":assert "NATIVE_CACHE_STREAM_RENDER PASS" in proc.stdout
                if label=="visibility-v2":assert "NATIVE_CACHE_VISIBILITY_RENDER PASS" in proc.stdout
                print("PASS",name,flush=True)
        reference=dirs[("vulkan","eager")]
        files=sorted(x.name for x in reference.glob("*.ppm"))
        assert files
        for key,d in dirs.items():
            assert sorted(x.name for x in d.glob("*.ppm"))==files,(key,files)
        for api in ("vulkan","d3d12"):
            for f in files:
                row=cmp(dirs[(api,"eager")]/f,dirs[(api,"stream")]/f)
                assert row["pixel_identical"],(label,api,f,row)
                results.append(dict(lane=label,api=api,capture=f,**row))
    (a.output/"stream-raster-parity.json").write_text(json.dumps(results,indent=2)+"\n",encoding="utf-8")
    print(f"PASS {len(results)} actual same-API eager/stream capture comparisons")
if __name__=="__main__":main()
