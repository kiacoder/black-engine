#!/usr/bin/env python3
"""Actual DCC-produced stress scene through six format paths, independent world-bound oracle."""
import argparse,hashlib,json,math,re,shutil,statistics,struct,subprocess,sys,tempfile,time,zlib
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def run(args,expected=0):
    t=time.perf_counter()
    p=subprocess.run([str(x) for x in args],capture_output=True,text=True,timeout=240)
    ms=(time.perf_counter()-t)*1000
    assert p.returncode==expected,(args,p.returncode,p.stdout[-2000:],p.stderr[-2000:])
    return p.stdout,ms
PART=re.compile(r"^Part (.+) vertices=(\d+) triangles=(\d+) low=([^ ]+) high=(.+)$")
WORLD=re.compile(r"^World part (\d+) triangles=(\d+) low=([^ ]+) high=(.+)$")
def native_bounds(output,blend):
    result=[]
    for line in output.splitlines():
        m=(WORLD if blend else PART).match(line)
        if not m:continue
        if blend: name,tri,lo,hi=m.groups()
        else: name,_,tri,lo,hi=m.groups()
        result.append((name,int(tri),[float(x) for x in lo.split(",")],[float(x) for x in hi.split(",")]))
    return result
def compare(output,refs,blend):
    parts=native_bounds(output,blend)
    assert len(parts)==len(refs),(len(parts),len(refs),output[:600])
    actual=list(parts);maxerr=0.
    for ref in refs:
        def err(p):return max(abs(a-b) for a,b in zip(p[2]+p[3],ref["low"]+ref["high"])) if p[1]==ref["triangles"] else math.inf
        index=min(range(len(actual)),key=lambda i:err(actual[i]))
        p=actual.pop(index);e=err(p)
        assert e<.0002,(ref,p,e)
        maxerr=max(maxerr,e)
    assert not actual
    return maxerr
def usd_per_path_payloads(path):
    # Independent byte-level oracle for the known one-frame generated USD fixture.
    # Preserve authored path identity; ignore only transient node enumeration.
    # Actual DCC exporter may enumerate root children differently in each file.
    b=path.read_bytes()
    magic,version,length,crc=struct.unpack_from("<8sIQI",b)
    assert magic==b"BLACKGEO" and version==1 and length==len(b)-24 and zlib.crc32(b[24:])==crc
    origin,frames,seconds,frame_bytes=struct.unpack_from("<IIdQ",b,24)
    assert origin==1 and frames==1 and seconds==0 and frame_bytes==len(b)-48
    offset=48
    def take(n):
        nonlocal offset
        start=offset;offset+=n
        assert n>=0 and offset<=len(b)
        return b[start:offset]
    def u():return struct.unpack("<I",take(4))[0]
    def image():
        w=u();h=u();take(1);n=u();assert n==w*h*4;take(n)
    parts={}
    for _ in range(u()):
        label=take(u()).decode()
        match=re.fullmatch(r"node_[0-9]+:(/.+)",label)
        assert match,label
        name=match.group(1)
        start=offset
        for size in (24,4,12,16,8,8,16,8,16,4):take(u()*size)
        take(8);present=take(1)[0]
        assert present in (0,1)
        if present:
            take(26);image();take(2);image();take(6);image();take(14);image();take(12)
        assert name not in parts
        parts[name]=hashlib.sha256(b[start:offset]).hexdigest()
    assert offset==len(b) and len(parts)==36
    return parts

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ("input","output","cache","cook","player"):p.add_argument("--"+n,type=Path,required=True)
    p.add_argument("--blender",type=Path)
    p.add_argument("--sdk-only",action="store_true",help="skip external Blender host: five checked-in USD/Alembic sources")
    p.add_argument("--repeats",type=int,default=3);p.add_argument("--strict-only",action="store_true")
    a=p.parse_args()
    for n in ("input","cache","cook","player"):setattr(a,n,getattr(a,n).resolve(strict=True))
    if not (a.sdk_only or a.strict_only):
        assert a.blender is not None
        a.blender=a.blender.resolve(strict=True)
    assert 1<=a.repeats<=5
    a.output=a.output.absolute();a.output.mkdir(exist_ok=False)
    oracle=json.loads((a.input/"oracle.json").read_text())
    refs=oracle["parts"];receipts={}
    assert len(refs)==36 and sum(r["triangles"] for r in refs)==33152
    suffixes=("usdz","abc") if a.strict_only else ("usd","usda","usdc","usdz","abc") if a.sdk_only else ("usd","usda","usdc","usdz","abc","blend")
    for ext in suffixes:
        original=a.input/("warehouse."+ext)
        assert sha(original)==oracle["source_files"][original.name]["sha256"]
        digests=[];errors=[];times=[];plays=[]
        for i in range(a.repeats):
            with tempfile.TemporaryDirectory(prefix="black-release-src-") as raw, tempfile.TemporaryDirectory(prefix="black-release-cook-") as native:
                project=Path(raw);local=project/original.name;shutil.copy2(original,local)
                cooked=Path(native)/("asset.bchar" if ext=="blend" else "asset.bgcache")
                start=time.perf_counter()
                if ext=="blend":
                    cmd=[sys.executable,ROOT/"tools/blender_asset_bridge.py","--source",local,"--project-root",project,"--output",cooked,
                         "--blender",a.blender,"--cook",a.cook,"--player",a.player,"--mode","static","--trusted-local-project"]
                    run(cmd)
                elif ext=="abc":
                    cmd=[sys.executable,ROOT/"tools/alembic_import_isolated.py","--cli",a.cache,local,cooked] if a.strict_only else [a.cache,"alembic-cook",local,cooked]
                    run(cmd)
                else:
                    stage=project/"snapshots"
                    cmd=[sys.executable,ROOT/"tools/usd_import_bridge.py",local,"--output",stage]
                    if a.strict_only:cmd+=["--strict-isolation"]
                    run(cmd)
                    run([sys.executable,ROOT/"tools/cook_geometry_cache.py",stage/"manifest.json","--cache-exe",a.cache,"--output",cooked])
                    shutil.rmtree(stage)
                times.append(round((time.perf_counter()-start)*1000,3))
                assert sha(local)==sha(original)
                local.unlink()
                if ext=="blend":
                    txt,_=run([a.cook,"inspect-world",cooked])
                    _,wall=run([a.player,cooked])
                else:
                    txt,_=run([a.cache,"sample",cooked,"0","--stream"])
                    _,wall=run([a.cache,"stream-play",cooked])
                errors.append(compare(txt,refs,ext=="blend"))
                plays.append(round(wall,3))
                digests.append(sha(cooked))
                if i==0:shutil.copy2(cooked,a.output/(ext+cooked.suffix))
        assert len(set(digests))==1,(ext,digests)
        receipts[ext]={"source_sha256":sha(original),"output_sha256":digests[0],"output_bytes":(a.output/(ext+(".bchar" if ext=="blend" else ".bgcache"))).stat().st_size,
          "parts":len(refs),"triangles":sum(r["triangles"] for r in refs),"max_bounds_error_m":max(errors),
          "import_wall_ms":times,"median_import_wall_ms":statistics.median(times),"source_free_play_wall_ms":plays,"repeat_exact":True}
        print("PASS",ext,json.dumps(receipts[ext]),flush=True)
    for ext in ("usd","usda","usdc","usdz"):
        if ext in receipts:
            parts=usd_per_path_payloads(a.output/(ext+".bgcache"))
            receipts[ext]["canonical_per_path_payload_sha256"]=hashlib.sha256(json.dumps(parts,sort_keys=True).encode()).hexdigest()
    if not a.strict_only:
        assert len({receipts[x]["canonical_per_path_payload_sha256"] for x in ("usd","usda","usdc","usdz")})==1
        print("PASS 36 exact per-authored-path mesh/material payloads across four USD DCC exports",flush=True)
    (a.output/"receipt.json").write_text(json.dumps(receipts,indent=2,sort_keys=True)+"\n",encoding="utf-8")
if __name__=="__main__":main()
