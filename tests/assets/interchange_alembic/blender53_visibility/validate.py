"""Independent cooked Alembic geometry/clock/material-partition oracle."""
import argparse, hashlib, json, math, shutil, struct, subprocess, tempfile, zlib
from pathlib import Path
import itertools

def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()
class Cursor:
    def __init__(self,data):self.data=data;self.pos=0
    def unpack(self,fmt):
        size=struct.calcsize("<"+fmt)
        assert self.pos+size<=len(self.data)
        values=struct.unpack_from("<"+fmt,self.data,self.pos);self.pos+=size
        return values
    def count(self):return self.unpack("I")[0]
    def bytes(self,size):
        assert 0<=size<=len(self.data)-self.pos
        data=self.data[self.pos:self.pos+size];self.pos+=size;return data
    def stream(self,fmt,max_count=100000):
        n=self.count()
        assert 0<=n<=max_count and n*struct.calcsize("<"+fmt)<=len(self.data)-self.pos
        return [self.unpack(fmt) for _ in range(n)]
    def string(self):return self.bytes(self.count()).decode("utf-8")
def cooked_frames(path):
    raw=path.read_bytes()
    magic,version,length,crc=struct.unpack_from("<8sIQI",raw)
    assert magic==b"BLACKGEO" and version in (1,2) and length==len(raw)-24
    assert zlib.crc32(raw[24:])==crc
    cursor=Cursor(raw[24:])
    origin,frames=cursor.unpack("II");assert origin==2 and frames==5
    for _ in range(frames):
        seconds,frame_size=cursor.unpack("dQ")
        p=Cursor(cursor.bytes(frame_size));parts={}
        count=p.count();assert 0<=count<=3
        for _ in range(count):
            name=p.string()
            vertices=[v[:3] for v in p.stream("ffffff")]
            indices=[i[0] for i in p.stream("I")]
            normals=p.stream("fff");tangents=p.stream("ffff");uvs=p.stream("ff")
            for fmt in ("HHHH","ffff","HHHH","ffff"):assert not p.stream(fmt),"Unexpected skin stream"
            p.stream("I") # material ID stream; face set is draw-part identity
            p.unpack("ff")
            present=p.unpack("B")[0];assert present==0,"Unexpected authored material shader"
            assert len(vertices)==len(normals)==len(uvs) and not tangents
            assert len(indices)%3==0 and all(0<=i<len(vertices) for i in indices)
            tris=[]
            for pos in range(0,len(indices),3):
                tris.append([{"position":vertices[i],"normal":normals[i],"uv":uvs[i]} for i in indices[pos:pos+3]])
            assert name not in parts;parts[name]=tris
        assert p.pos==len(p.data)
        yield seconds,parts
    assert cursor.pos==len(cursor.data)

def align(a,b):
    # Preserve triangle winding; compare cyclic permutations only.
    best=None
    for offset in range(3):
        q=b[offset:]+b[:offset]
        errors=[max(math.dist(x[attr],y[attr]) for x,y in zip(a,q)) for attr in ("position","normal","uv")]
        if best is None or max(errors)<max(best):best=errors
    return best

def check_cooked(cache,oracle):
    expected=json.loads(oracle.read_text())
    maximum=[0.,0.,0.]
    for (seconds,parts),frame in zip(cooked_frames(cache),expected["frames"],strict=True):
        assert abs(seconds-frame["seconds"])<1e-10,(seconds,frame["seconds"])
        expected_count=sum(len(m) for m in frame["objects"].values())
        assert len(parts)==expected_count,(frame["frame"],list(parts),expected_count)
        for obj,buckets in frame["objects"].items():
            for mat,expected_tris in buckets.items():
                matches=[k for k in parts if obj in k and k.endswith("/"+mat)]
                assert len(matches)==1,(obj,mat,list(parts))
                actual=list(parts.pop(matches[0]))
                assert len(actual)==len(expected_tris),(frame["frame"],obj,mat,len(actual),len(expected_tris))
                for tri in expected_tris:
                    i=min(range(len(actual)),key=lambda i:max(align(tri,actual[i])))
                    err=align(tri,actual.pop(i))
                    assert max(err)<2e-5,(frame["frame"],obj,mat,err,tri)
                    maximum=[max(x,y) for x,y in zip(maximum,err)]
        assert not parts
        print("PASS time / visibility / object / face-set / position / normal / UV / winding",frame["frame"],seconds,expected_count)
    return maximum

def compare_author_archive(author_path,archive_path):
    """Report source-author vs actual issued archive discrepancy explicitly."""
    author=json.loads(author_path.read_text());archive=json.loads(archive_path.read_text())
    assert author["source_sha256"]==archive["source_sha256"]
    report=[]
    for a,b in zip(author["frames"],archive["frames"],strict=True):
        assert a["frame"]==b["frame"] and a["seconds"]==b["seconds"]
        assert set(a["objects"])==set(b["objects"]), "Blender archive reimport visibility differs from author"
        maximum=[0.,0.,0.]
        for obj,buckets in a["objects"].items():
            assert set(buckets)==set(b["objects"][obj])
            for material,triangles in buckets.items():
                actual=list(b["objects"][obj][material])
                assert len(actual)==len(triangles)
                for tri in triangles:
                    i=min(range(len(actual)),key=lambda i:align(tri,actual[i])[2])
                    err=align(tri,actual.pop(i))
                    maximum=[max(x,y) for x,y in zip(maximum,err)]
                assert not actual
        record={"frame":a["frame"],"max_position_m":maximum[0],"max_normal":maximum[1],"max_uv":maximum[2]}
        if a["frame"]==14:
            # Deliberately retain real Blender 5.3 exporter discrepancy:
            # hidden samples are omitted from mesh clock; reappearing panel
            # receives final .25 local Y/Z lift rather than .1875 at frame14.
            assert .16<maximum[0]<.17 and .045<maximum[1]<.046 and maximum[2]<1e-6,record
            print("DOCUMENTED BLENDER EXPORTER AUTHOR-INTENT DISCREPANCY",record,flush=True)
        else:
            assert max(maximum)<2e-5,record
        report.append(record)
    return report

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache",type=Path,required=True,help="Native Alembic-enabled black_geometry_cache CLI")
    input=parser.add_mutually_exclusive_group()
    input.add_argument("--fixtures",type=Path,default=Path(__file__).parent/"original")
    input.add_argument("--blender",type=Path,help="Generate fresh native 5.3 source and independent oracle")
    parser.add_argument("--affine-only",action="store_true",help="Old native profile can run non-visibility acceptance separately")
    parser.add_argument("--output-dir",type=Path,help="Retain verified source-free native cache assets and receipts (no overwrite)")
    parser.add_argument("--streaming",action="store_true",help="Also verify native streaming playback matches loaded cache")
    a=parser.parse_args();a.cache=a.cache.resolve(strict=True)
    names=["blender53_deform_affine"]+([] if a.affine_only else ["blender53_deform_visibility","blender53_deform_empty_visibility"])
    labels={"blender53_deform_affine":"alembic-affine","blender53_deform_visibility":"alembic-visibility","blender53_deform_empty_visibility":"alembic-empty-visibility"}
    if a.output_dir:
        a.output_dir.mkdir(parents=True,exist_ok=True)
        assert all(not (a.output_dir/(labels[n]+suffix)).exists() for n in names for suffix in (".bgcache",".receipt.json")),"Refusing to overwrite previous package"
    with tempfile.TemporaryDirectory(prefix="black-abc-dcc-source-") as source, tempfile.TemporaryDirectory(prefix="black-abc-dcc-cooked-only-") as cooked:
        s=Path(source);c=Path(cooked);results={}
        if a.blender:
            subprocess.run([str(a.blender.resolve(strict=True)),"--background","--factory-startup","--disable-autoexec","--python-exit-code","17","--python",str(Path(__file__).with_name("generate.py").resolve()),"--",source],check=True,capture_output=True,timeout=60)
        for name in names:
            src=s/(name+".abc");expected=s/(name+".oracle.json")
            if not a.blender:
                shutil.copyfile(a.fixtures/src.name,src);shutil.copyfile(a.fixtures/expected.name,expected)
            source_hash=sha(src)
            assert source_hash==json.loads(expected.read_text())["source_sha256"]
            archive_oracle=None;author_discrepancy=None
            if name.endswith("visibility"):
                archive_oracle=s/(name+".archive-oracle.json")
                if a.blender:
                    subprocess.run([str(a.blender.resolve(strict=True)),"--background","--factory-startup","--disable-autoexec","--python-exit-code","17","--python",str(Path(__file__).with_name("archive_oracle.py").resolve()),"--",str(src),str(archive_oracle)],check=True,capture_output=True,timeout=60)
                else:
                    shutil.copyfile(a.fixtures/archive_oracle.name,archive_oracle)
                assert json.loads(archive_oracle.read_text())["source_sha256"]==source_hash
                author_discrepancy=compare_author_archive(expected,archive_oracle)
            inspect=subprocess.check_output([str(a.cache),"alembic-inspect",str(src)],text=True,timeout=60)
            assert "sample count: 5" in inspect,inspect
            dest=c/(name+".bgcache")
            report=subprocess.check_output([str(a.cache),"alembic-cook",str(src),str(dest)],text=True,timeout=60)
            assert "5 authored samples" in report and "archive opens: 1" in report and "schedule scans: 1" in report,report
            assert sha(src)==source_hash
            errors=check_cooked(dest,archive_oracle or expected)
            results[name]={"source_sha256":source_hash,"cooked_sha256":sha(dest),"max_position_m":errors[0],"max_normal":errors[1],"max_uv":errors[2],
                "source":src.name,"frames":[{"frame":x["frame"],"seconds":x["seconds"],"parts":sum(len(b) for b in x["objects"].values())} for x in json.loads(expected.read_text())["frames"]],
                "native_inspect":inspect,"native_cook":report,
                "geometry_oracle":"independent Blender ABC re-import (actual archive)" if archive_oracle else "independent Blender authoring scene",
                "documented_author_vs_archive_discrepancy":author_discrepancy}
            print("PASS cooked independent oracle",name,{k:results[name][k] for k in ("source_sha256","cooked_sha256","max_position_m","max_normal","max_uv")},flush=True)
            def part_lines(at,interpolate=False):
                args=[str(a.cache),"sample",str(dest),format(at,".17g")]
                if interpolate:args.append("--interpolate")
                report=subprocess.check_output(args,text=True,timeout=60)
                return [line for line in report.splitlines() if line.startswith("Part ")],report
            for frame in range(11,15):
                authored,report=part_lines((frame+.00001)/30)
                midpoint,_=part_lines((frame+.5)/30)
                assert authored==midpoint,"Previous-sample hold mismatch"
                if name.endswith("visibility") and set(json.loads(expected.read_text())["frames"][frame-11]["objects"])!=set(json.loads(expected.read_text())["frames"][frame-10]["objects"]):
                    incompatible,report=part_lines((frame+.5)/30,True)
                    assert "incompatible-previous-hold" in report and incompatible==authored,report
            print("PASS native previous-sample hold and visibility discontinuity guard",name,flush=True)
        shutil.rmtree(s)
        for dest in c.glob("*.bgcache"):
            report=subprocess.check_output([str(a.cache),"play",str(dest)],cwd=c,text=True,timeout=60)
            assert "SELF_CONTAINED_GEOMETRY_CACHE_PLAYBACK PASS" in report,report
            results[dest.stem]["native_source_free_play"]=report
            if a.streaming:
                stream=subprocess.check_output([str(a.cache),"stream-play",str(dest)],cwd=c,text=True,timeout=60)
                assert "SELF_CONTAINED_GEOMETRY_CACHE_PLAYBACK PASS" in stream,stream
                def frames(text):return [line for line in text.splitlines() if line.startswith("Sample ") or line.startswith("Geometry position hash:")]
                assert frames(report)==frames(stream),"Native loaded/streaming playback differs"
                results[dest.stem]["native_source_free_stream_play"]=stream
                print("PASS identical source-free streaming play",dest.name,flush=True)
            print("PASS source-free native cache play",dest.name,flush=True)
        if a.output_dir:
            for dest in c.glob("*.bgcache"):
                label=labels[dest.stem]
                with (a.output_dir/(label+".bgcache")).open("xb") as f:f.write(dest.read_bytes())
                with (a.output_dir/(label+".receipt.json")).open("x",encoding="utf-8") as f:
                    json.dump(results[dest.stem],f,indent=2,sort_keys=True);f.write("\n")
    return 0
if __name__=="__main__":raise SystemExit(main())
