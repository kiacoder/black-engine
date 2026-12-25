"""Independent bounded BLACKGEO v1 cache wire oracle for QA fixtures.

Reads only the emitted, bounded geometry cache; no source SDK or runtime.
"""
import json,math,struct,zlib
from pathlib import Path

def read_cache(path):
    data=Path(path).read_bytes()
    assert len(data)<=256*1024*1024
    magic,version,length,crc=struct.unpack_from("<8sIQI",data)
    assert magic==b"BLACKGEO" and version==1 and length==len(data)-24 and zlib.crc32(data[24:])==crc
    origin,count=struct.unpack_from("<II",data,24)
    assert origin==1 and 1<=count<=64
    off=32;frames=[]
    for _ in range(count):
        seconds,size=struct.unpack_from("<dQ",data,off);off+=16
        end=off+size;assert end<=len(data) and math.isfinite(seconds)
        def take(n):
            nonlocal off
            assert 0<=n<=end-off
            b=data[off:off+n];off+=n;return b
        def u():return struct.unpack("<I",take(4))[0]
        def byte():return take(1)[0]
        def stream(fmt):
            n=u();stride=struct.calcsize("<"+fmt);assert n<=1000000
            return list(struct.iter_unpack("<"+fmt,take(n*stride)))
        def image():
            w,h=u(),u();encoding=byte();s=u()
            assert w<=8192 and h<=8192 and s==w*h*4 and s<=64*1024*1024
            take(s)
        def material():
            start=off;present=byte();assert present in (0,1)
            if present:
                take(24);take(2);image()
                take(2);image()
                take(6);image()
                take(14);image()
                take(12) # alpha enum, cutoff, sidedness and six material flags
            return data[start:off]
        parts=[]
        n=u();assert 1<=n<=4096
        for _ in range(n):
            name=take(u()).decode("utf-8")
            vertices=stream("ffffff");indices=[v[0] for v in stream("I")]
            normals=stream("fff");tangents=stream("ffff");uv=stream("ff")
            for fmt in ("HHHH","ffff","HHHH","ffff"):
                assert not stream(fmt),"static cache must not retain skin weights"
            triangle_materials=stream("I");pbr=take(8);mat=material()
            assert len(normals)==len(vertices) and all(0<=i<len(vertices) for i in indices)
            parts.append({"name":name,"vertices":vertices,"indices":indices,"normals":normals,"tangents":tangents,
                          "uv":uv,"triangle_materials":triangle_materials,"pbr":pbr,"material":mat})
        assert off==end,(off,end)
        frames.append((seconds,parts))
    assert off==len(data)
    return frames

def compare_cache_bytes(a,b):
    one,two=read_cache(a),read_cache(b);assert len(one)==len(two)
    worst={"seconds":0.,"position_m":0.,"normal":0.,"color":0.,"tangent":0.,"uv":0.}
    changed_frames=0
    for (t,parts),(u,other) in zip(one,two):
        worst["seconds"]=max(worst["seconds"],abs(t-u))
        assert len(parts)==len(other)
        changed=t!=u
        for p,q in zip(parts,other):
            for key in ("name","indices","triangle_materials","pbr","material"):assert p[key]==q[key],key
            for key,label,selector in (("vertices","position_m",slice(0,3)),("vertices","color",slice(3,6)),
                                       ("normals","normal",slice(None)),("tangents","tangent",slice(None)),("uv","uv",slice(None))):
                assert len(p[key])==len(q[key])
                for x,y in zip(p[key],q[key]):
                    # Bitwise differences including signed zero are also reflected in the file hash.
                    if x!=y:changed=True
                    worst[label]=max(worst[label],math.dist(x[selector],y[selector]))
        changed_frames+=changed
    assert worst["seconds"]<1e-10 and max(v for k,v in worst.items() if k!="seconds")<5e-5,worst
    return {"frames":len(one),"numerically_changed_frames":changed_frames,"max":worst}

def cache_glb_parity(path,meta,folder,glb_arrays):
    frames=read_cache(path);assert len(frames)==len(meta["frames"])
    maximum=[0.,0.];corners=0
    for (seconds,parts),f in zip(frames,meta["frames"]):
        assert abs(seconds-f["seconds"])<1e-10 and len(parts)==len(f["parts"])
        for i,(p,name) in enumerate(zip(parts,f["parts"])):
            assert p["name"]==f"node_{i}:{name}/prim_0",(p["name"],name)
            expected=glb_arrays(folder/f["file"],name)
            actual=([p["vertices"][j][:3] for j in p["indices"]],[p["normals"][j] for j in p["indices"]])
            for k,(a,b) in enumerate(zip(actual,expected)):
                assert len(a)==len(b)
                maximum[k]=max(maximum[k],max(math.dist(x,y) for x,y in zip(a,b)))
            corners+=len(p["indices"])
    assert max(maximum)<5e-5,maximum
    return {"corner_count":corners,"max":maximum}

def test_native_repeat(cache_exe):
    """Exercise the standalone numeric oracle on independently cooked fixtures."""
    import hashlib
    import sys
    import tempfile
    root = Path(__file__).resolve().parents[1]
    sys.path.insert(0, str(root / "tools"))
    from cook_geometry_cache import cook
    fixture = root / "tests/assets/interchange_corpus/khronos/Box/Box.glb"
    data = fixture.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    with tempfile.TemporaryDirectory(prefix="black-cache-numeric-") as work:
        work = Path(work)
        frames = []
        for i, t in enumerate((-0.25, 1.0)):
            name = f"frame-{i:06}.glb"
            (work / name).write_bytes(data)
            frames.append({"seconds": t, "file": name, "bytes": len(data), "sha256": digest})
        source = work / "manifest.json"
        manifest = {"schema": "black.usd-bridge.v1", "source_sha256": digest, "frames": frames}
        source.write_text(json.dumps(manifest), encoding="utf-8")
        first, second = work / "first.bgcache", work / "second.bgcache"
        cook(source, cache_exe, first)
        cook(source, cache_exe, second)
        report = compare_cache_bytes(first, second)
        assert report["frames"] == 2 and report["numerically_changed_frames"] == 0, report
        assert all(value == 0. for value in report["max"].values()), report
        assert [seconds for seconds, _ in read_cache(first)] == [-0.25, 1.]
        # A separate valid cache with a different authored clock must not be
        # accepted as numerically equivalent. No corrupt input or huge allocation.
        frames[1]["seconds"] = 1.125
        source.write_text(json.dumps(manifest), encoding="utf-8")
        changed = work / "changed-clock.bgcache"
        cook(source, cache_exe, changed)
        try:
            compare_cache_bytes(first, changed)
        except AssertionError:
            pass
        else:
            raise AssertionError("numeric oracle accepted a changed frame clock")
        return {"repeat": report, "changed_clock_rejected": True}


def main():
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("caches", nargs="*", type=Path)
    parser.add_argument("--cache-exe", type=Path,
                        help="cook two independent fixture caches and a changed-clock control")
    args = parser.parse_args()
    if args.cache_exe is not None and not args.caches:
        report = test_native_repeat(args.cache_exe.resolve(strict=True))
    elif args.cache_exe is None and len(args.caches) == 2:
        report = compare_cache_bytes(*args.caches)
    else:
        parser.error("provide two cache files or --cache-exe")
    print(json.dumps(report, indent=2))


if __name__=="__main__":
    main()
