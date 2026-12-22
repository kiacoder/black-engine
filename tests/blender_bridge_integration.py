"""Run actual pinned Blender + engine acceptance, no network/third-party assets."""
import argparse, json, math, sys, tempfile, subprocess
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
from blender_asset_bridge import bridge, BridgeError, digest, validate_glb

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ("blender","cook","player","inspect"): parser.add_argument("--"+name,type=Path,required=True)
    a=parser.parse_args()
    for name in ("blender","cook","player","inspect"): setattr(a,name,getattr(a,name).resolve(strict=True))
    with tempfile.TemporaryDirectory(prefix="black-blend-regression-") as d:
        path=Path(d)
        args=[str(a.blender),"--background","--factory-startup","--disable-autoexec","--python-exit-code","17"]
        subprocess.run(args+["--python",str(ROOT/"tests/assets/interchange_blend_bridge/generate_fixtures.py"),"--",d],check=True,capture_output=True,timeout=60)
        def run(name,mode,output=None):
            return bridge(path/(name+".blend"),path,path/(output or name+".bchar"),a.blender,a.cook,a.player,mode,60)
        original={x:digest(path/(x+".blend")) for x in ("panels","sleeve")}
        panels=run("panels","static")
        sleeve=run("sleeve","animated")
        assert panels["blender"]["mesh_objects"]==2 and panels["blender"]["packed_images"]==1
        assert "Parts: 3" in panels["native_summary"] and "Embedded material bytes: 16" in panels["native_summary"]
        assert sleeve["blender"]["bones"]==2 and sleeve["blender"]["vertices"]==84 and sleeve["runtime_verified"]
        assert "Triangles: 144" in sleeve["native_summary"] and "1 seconds" in sleeve["native_summary"]
        assert original=={x:digest(path/(x+".blend")) for x in original}
        print("PASS static + rig source/cooked playback; source file hashes unchanged")
        outputhash=digest(path/"panels.bchar")
        for name,mode,output,phrase in [
            ("panels","static","panels.bchar","OUTPUT_EXISTS"),
            ("sleeve","static","static-rig.bchar","Armatures require animated mode"),
            ("procedural","static","procedural.bchar","Unsupported material graph"),
            ("unpacked","static","unpacked.bchar","Unpacked external image"),
            ("text","static","script.bchar","UNSUPPORTED_DATABLOCK")]:
            try:
                run(name,mode,output)
            except BridgeError as e:
                assert phrase in str(e) or phrase==e.code,(name,e.code,str(e))
                if output!="panels.bchar": assert not (path/output).exists()
                print("PASS rejection",name,mode,e.code)
            else:
                raise AssertionError("Unexpected successful import :"+name)
        assert outputhash==digest(path/"panels.bchar")
        glb=path/"sleeve.glb"
        subprocess.run(args+["--python",str(ROOT/"tools/blender_bridge_worker.py"),"--",str(path/"sleeve.blend"),str(glb),str(path/"worker.json"),"animated"],check=True,capture_output=True,timeout=60)
        validate_glb(glb)
        lines=iter((path/"sleeve_reference.txt").read_text().splitlines())
        for header in lines:
            frame,count=map(int,header.split())
            expected=[tuple(map(float,next(lines).split())) for _ in range(count)]
            time=(frame-1)/24
            out=subprocess.check_output([str(a.inspect),"--skin-frame",str(glb),"0",str(time)],text=True,timeout=60)
            actual=[tuple(map(float,line[2:].split())) for line in out.splitlines() if line.startswith("v ")]
            assert len(actual)==count
            error=max(max(min(math.dist(x,y) for y in expected) for x in actual),max(min(math.dist(x,y) for y in actual) for x in expected))
            assert error<2e-5,(frame,error)
            print("PASS independent Blender vs native GLB skin",frame,time,error)
        for f in path.glob("*.blend"): f.unlink()
        glb.unlink()
        for asset in ["panels.bchar","sleeve.bchar"]:
            subprocess.run([str(a.player),str(path/asset)],check=True,capture_output=True,timeout=60)
        print("PASS standalone playback with ALL source blend/GLB files removed")
    return 0
if __name__=="__main__": sys.exit(main())
