"""Run actual pinned Blender + engine acceptance, no network/third-party assets."""
import argparse, json, math, sys, tempfile, subprocess, struct, itertools, zlib
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
from blender_asset_bridge import bridge, BridgeError, digest, validate_glb

def check_evaluated_cooked(path,reference):
    """Fixture-specific independent V2 cooked static mesh archive reader."""
    blob=path.read_bytes()
    magic,version,length,crc=struct.unpack_from("<8sIQI",blob)
    assert magic==b"BLACKCHR" and version==2 and length==len(blob)-24 and zlib.crc32(blob[24:])==crc
    pos=24
    def read(fmt):
        nonlocal pos
        values=struct.unpack_from("<"+fmt,blob,pos);pos+=struct.calcsize("<"+fmt)
        return values
    def skip(n):
        nonlocal pos
        assert n>=0 and pos+n<=len(blob)
        pos+=n
    def count():return read("I")[0]
    def string():skip(count())
    skip(8)
    for _ in range(count()):skip(8);string();skip(4+192)
    for _ in range(count()):string();skip(16)
    assert count()==0 # no skins
    result=[]
    for _ in range(count()):
        skip(16)
        vertices=[read("ffffff")[:3] for _ in range(count())]
        indices=[count() for _ in range(count())]
        for stride in (12,16,8,8,16,8,16,4):skip(count()*stride)
        metallic,roughness=read("ff")
        assert read("B")[0]==1
        skip(24)
        for initial in (2,2,6,14):
            skip(initial);skip(9);skip(count())
        skip(12) # alpha mode, cutoff, double sided and six feature flags
        assert count()==0 # no morphs
        triangles=[tuple(vertices[i] for i in indices[j:j+3]) for j in range(0,len(indices),3)]
        result.append((metallic,triangles))
    oracle=json.loads(reference.read_text())
    def error(a,b):
        return min(max(math.dist(x,y) for x,y in zip(a,p)) for p in itertools.permutations(b))
    assert len(result)==len(oracle)
    for name,expected in oracle.items():
        metallic={"PanelLow":.31,"PanelHigh":.73}[name]
        match=[tris for m,tris in result if abs(m-metallic)<1e-6]
        assert len(match)==1 and len(match[0])==len(expected)
        actual=list(match[0]);maximum=0.
        for tri in expected:
            idx=min(range(len(actual)),key=lambda i:error(tri,actual[i]))
            delta=error(tri,actual.pop(idx));assert delta<2e-5,(name,delta)
            maximum=max(maximum,delta)
        assert not actual
        print("PASS independent Blender modifier triangle/cooked material",name,len(expected),maximum)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ("blender","cook","player","inspect"): parser.add_argument("--"+name,type=Path,required=True)
    parser.add_argument("--author-blender",type=Path,help="Generate fixture on this exact older host; test import on --blender")
    parser.add_argument("--reject-host",type=Path,help="Prove a source/host mismatch refuses before publication")
    a=parser.parse_args()
    for name in ("blender","cook","player","inspect"): setattr(a,name,getattr(a,name).resolve(strict=True))
    for name in ("author_blender","reject_host"):
        if getattr(a,name): setattr(a,name,getattr(a,name).resolve(strict=True))
    with tempfile.TemporaryDirectory(prefix="black-blend-regression-") as d:
        path=Path(d)
        args=[str(a.blender),"--background","--factory-startup","--disable-autoexec","--python-exit-code","17"]
        author_args=[str(a.author_blender or a.blender),*args[1:]]
        subprocess.run(author_args+["--python",str(ROOT/"tests/assets/interchange_blend_bridge/generate_fixtures.py"),"--",d],check=True,capture_output=True,timeout=60)
        subprocess.run(author_args+["--python",str(ROOT/"tests/assets/interchange_blend_bridge/generate_multirig.py"),"--",d],check=True,capture_output=True,timeout=60)
        def run(name,mode,output=None,allow_compressed=False):
            return bridge(path/(name+".blend"),path,path/(output or name+".bchar"),a.blender,a.cook,a.player,mode,60,allow_compressed)
        original={x:digest(path/(x+".blend")) for x in ("panels","sleeve")}
        project_dir=path/"project-root";project_dir.mkdir()
        (project_dir/".blender_project").mkdir()
        try:
            bridge(path/"panels.blend",path,project_dir/"forbidden.bchar",a.blender,a.cook,a.player,"static",60)
            raise AssertionError("Unexpected project marker acceptance")
        except BridgeError as e:
            assert e.code=="PROJECT_CONFIGURATION" and not (project_dir/"forbidden.bchar").exists()
            print("PASS project-marker ancestry rejected before host launch")
        if a.reject_host:
            for name,compressed in (("pbr",False),("pbr-compressed",True)):
                bad=path/(name+"-wrong-host.bchar")
                try:
                    bridge(path/(name+".blend"),path,bad,a.reject_host,a.cook,a.player,"static",60,compressed)
                    raise AssertionError("Unexpected mismatched source/host acceptance")
                except BridgeError as e:
                    assert "Unqualified source/host pair" in str(e) and not bad.exists(),str(e)
                    print("PASS source/host mismatch",name)
        panels=run("panels","static")
        sleeve=run("sleeve","animated")
        pbr=run("pbr","static")
        multi=run("multiskin","animated")
        mixed=run("mixed","animated")
        multirig=run("multirig","animated")
        evaluated=run("evaluated","static")
        compressed=run("pbr-compressed","static",allow_compressed=True)
        assert compressed["source_compression"]["frames"]>=1 and compressed["cooked_sha256"]==pbr["cooked_sha256"]
        print("PASS real Blender compressed source equals uncompressed PBR native output")
        assert evaluated["blender"]["evaluated_modifiers"]=={"EvaluatedPanel":["MIRROR","ARRAY","TRIANGULATE"]}
        assert "Triangles: 18" in evaluated["native_summary"]
        check_evaluated_cooked(path/"evaluated.bchar",path/"evaluated_reference.json")
        assert multirig["expected_native_skins"]==2 and multirig["blender"]["skin_owners"]=={"SecondSleeve":"SecondRig","Sleeve":"SleeveRig"}
        assert "Skins: 2" in multirig["native_summary"] and "Vertices: 168" in multirig["native_summary"]
        assert panels["blender"]["mesh_objects"]==2 and panels["blender"]["packed_images"]==1
        assert "Parts: 3" in panels["native_summary"] and "Embedded material bytes: 16" in panels["native_summary"]
        assert sleeve["blender"]["bones"]==2 and sleeve["blender"]["vertices"]==84 and sleeve["runtime_verified"]
        assert "Triangles: 144" in sleeve["native_summary"] and "1 seconds" in sleeve["native_summary"]
        assert original=={x:digest(path/(x+".blend")) for x in original}
        print("PASS static + rig source/cooked playback; source file hashes unchanged")
        assert pbr["blender"]["material_map_roles"]["FullPackedPBR"]==["baseColor","emissive","metallicRoughness","normal"]
        assert "Embedded material bytes: 64" in pbr["native_summary"] and "Parts: 3" in pbr["native_summary"]
        blob=(path/"pbr.bchar").read_bytes()
        offsets=[]
        for rgb,encoding in [((40,100,180),1),((255,64,192),0),((128,128,255),0),((10,200,30),1)]:
            pattern=bytes((*rgb,255))*4
            offset=blob.find(pattern)
            assert offset>=13 and blob.count(pattern)==1,(rgb,offset)
            assert struct.unpack_from("<IIBI",blob,offset-13)==(2,2,encoding,16)
            offsets.append(offset)
        assert offsets==sorted(offsets),offsets
        assert abs(struct.unpack_from("<f",blob,offsets[2]-17)[0]-.65)<1e-6
        print("PASS four decoded cooked texture maps, channel bytes, encoding, normal strength, native material part count")
        assert mixed["blender"]["skinned_meshes"]==2 and mixed["blender"]["rigid_meshes"]==1
        assert "Parts: 3" in mixed["native_summary"] and "Vertices: 172" in mixed["native_summary"] and "Clips: 1" in mixed["native_summary"]
        assert multi["blender"]["skinned_meshes"]==2
        assert "Parts: 2" in multi["native_summary"] and "Vertices: 168" in multi["native_summary"] and "Clips: 1" in multi["native_summary"]
        outputhash=digest(path/"panels.bchar")
        negatives=[
            ("panels","static","panels.bchar","OUTPUT_EXISTS"),
            ("sleeve","static","static-rig.bchar","Armatures require animated mode"),
            ("procedural","static","procedural.bchar","Unsupported material graph"),
            ("unpacked","static","unpacked.bchar","Unpacked external image"),
            ("text","static","script.bchar","UNSUPPORTED_DATABLOCK"),
            ("mixed_visibility","animated","mixed_visibility.bchar","Unsupported/duplicate animation channel"),
            ("pbr_wrong_channel","static","wrong-channel.bchar","Unsupported input wiring: Roughness"),
            ("compressed","static","compressed.bchar","UNSUPPORTED_HEADER"),
            ("linked","static","linked.bchar","UNSUPPORTED_DATABLOCK"),
            ("modifier-budget","static","modifier-budget.bchar","Array external object"),
            ("modifier-dynamic-fit","static","modifier-dynamic-fit.bchar","Array external object")]
        if (path/"pointcloud53.blend").exists():
            negatives.append(("pointcloud53","static","pointcloud.bchar","Unsupported object type: POINTCLOUD"))
        for name,mode,output,phrase in negatives:
            try:
                run(name,mode,output)
            except BridgeError as e:
                assert phrase in str(e) or phrase==e.code,(name,e.code,str(e))
                if output!="panels.bchar": assert not (path/output).exists()
                print("PASS rejection",name,mode,e.code)
            else:
                raise AssertionError("Unexpected successful import :"+name)
        assert outputhash==digest(path/"panels.bchar")
        for name in ("sleeve","multiskin","mixed","multirig"):
            glb=path/(name+".glb")
            subprocess.run(args+["--python",str(ROOT/"tools/blender_bridge_worker.py"),"--",str(path/(name+".blend")),str(glb),str(path/"worker.json"),"animated"],check=True,capture_output=True,timeout=60)
            validate_glb(glb)
            lines=iter((path/(name+"_reference.txt")).read_text().splitlines())
            for header in lines:
                frame,count=map(int,header.split())
                expected=[tuple(map(float,next(lines).split())) for _ in range(count)]
                time=(frame-1)/24
                out=subprocess.check_output([str(a.inspect),"--skin-frame",str(glb),"0",str(time)],text=True,timeout=60)
                actual=[tuple(map(float,line[2:].split())) for line in out.splitlines() if line.startswith("v ")]
                assert len(actual)==count
                error=max(max(min(math.dist(x,y) for y in expected) for x in actual),max(min(math.dist(x,y) for y in actual) for x in expected))
                assert error<2e-5,(frame,error)
                print("PASS independent Blender vs native GLB skin",name,frame,time,error)
        for f in path.glob("*.blend"): f.unlink()
        for glb in path.glob("*.glb"): glb.unlink()
        for asset in ["panels.bchar","sleeve.bchar","pbr.bchar","multiskin.bchar","mixed.bchar","multirig.bchar","pbr-compressed.bchar","evaluated.bchar"]:
            subprocess.run([str(a.player),str(path/asset)],check=True,capture_output=True,timeout=60)
        print("PASS standalone playback with ALL source blend/GLB files removed")
    return 0
if __name__=="__main__": sys.exit(main())
