"""Real Blender relative shape-key integration; source-free native/editor oracle."""
import argparse, itertools, json, math, shutil, subprocess, sys, tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
from blender_asset_bridge import digest
def call(argv):
    return subprocess.run([str(x) for x in argv],capture_output=True,text=True,timeout=120)
def checked(argv):
    result=call(argv)
    assert result.returncode==0,(argv,result.stdout,result.stderr)
    return result.stdout
def compare(output,expected):
    corners=[tuple(map(float,l.split()[2:5])) for l in output.splitlines() if l.startswith("Corner ")]
    assert len(corners)==len(expected)*3
    actual=[corners[i:i+3] for i in range(0,len(corners),3)]
    def error(a,b):return min(max(math.dist(x,y) for x,y in zip(a,p)) for p in itertools.permutations(b))
    max_error=0.
    for tri in expected:
        i=min(range(len(actual)),key=lambda i:error(tri,actual[i]))
        max_error=max(max_error,error(tri,actual.pop(i)))
    assert not actual and max_error<2e-5,max_error
    return max_error
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ("blender","cook","player","out"):
        parser.add_argument("--"+name,type=Path,required=True)
    parser.add_argument("--fixtures",type=Path)
    a=parser.parse_args()
    for name in ("blender","cook","player"):
        setattr(a,name,getattr(a,name).resolve(strict=True))
    a.out.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="black-shape24-") as tmp:
        path=Path(tmp)
        if a.fixtures:
            for f in a.fixtures.iterdir():
                if f.suffix in {".blend",".json"}:shutil.copyfile(f,path/f.name)
        else:
            checked([a.blender,"--background","--factory-startup","--disable-autoexec","--python-exit-code","17","--python",
                ROOT/"tests/assets/interchange_blend_bridge/generate_shapes.py","--",path])
            originals=a.out/"originals";originals.mkdir(exist_ok=True)
            for f in path.iterdir():
                if f.suffix in {".blend",".json"}:shutil.copyfile(f,originals/f.name)
        hashes={f.name:digest(f) for f in path.glob("*.blend")}
        def convert(name,mode="animated",output=None):
            return call([sys.executable,ROOT/"tools/blender_asset_bridge.py","--source",path/(name+".blend"),"--project-root",path,
                "--output",output or a.out/(name+".bchar"),"--blender",a.blender,"--cook",a.cook,"--player",a.player,
                "--mode",mode,"--trusted-local-project"])
        for name,skins in (("shape",0),("shape-rig",1)):
            result=convert(name);assert result.returncode==0,result.stdout+result.stderr
            receipt=json.loads(result.stdout);assert receipt["expected_native_morphs"]==4 and receipt["expected_native_skins"]==skins
            assert receipt["expected_native_parts"]==2 and receipt["runtime_verified"]
            assert receipt["blender"]["morphs"]["MorphPanel"]["names"]==["Bend","Lift"]
            (a.out/(name+".receipt.json")).write_text(result.stdout,encoding="utf-8")
            print("PASS actual bridge",name,receipt["cooked_sha256"],flush=True)
        for name,mode,phrase in (("shape","static","Shape keys require animated mode"),
            ("shape-relative-invalid","animated","Only unmasked, unmuted Basis-relative"),
            ("shape-muted-invalid","animated","Only unmasked, unmuted Basis-relative"),
            ("shape-curve-invalid","animated","integer-frame linear")):
            out=path/"bad.bchar";result=convert(name,mode,out)
            assert result.returncode==2 and phrase in result.stdout and not out.exists(),(name,result.stdout,result.stderr)
            print("PASS refusal",name,mode,flush=True)
        assert hashes=={f.name:digest(f) for f in path.glob("*.blend")}
        # Original Blender source is absent from the source-free inspection path.
        for f in path.glob("*.blend"):f.unlink()
        for name in ("shape","shape-rig"):
            asset=a.out/(name+".bchar")
            expected=json.loads((path/(name+"_reference.json")).read_text())
            for frame,triangles in expected.items():
                t=(int(frame)-1)/24
                output=checked([a.cook,"inspect-pose",asset,str(t)])
                print("PASS source-free cooked triangle",name,frame,compare(output,triangles),flush=True)
            checked([a.player,asset])
        edit=checked([a.cook,"inspect-morph",a.out/"shape.bchar",".5","0","0",".35"])
        assert "Driver Bend default=" in edit and "Linked parts 2" in edit
        expected=json.loads((path/"shape_edit_reference.json").read_text())
        print("PASS source-free linked logical editor override + native undo/redo",compare(edit,expected),flush=True)
    return 0
if __name__=="__main__":sys.exit(main())
