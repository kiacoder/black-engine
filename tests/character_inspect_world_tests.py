"""Native cooked world-space inspector, independent public unit-cube oracle."""
import argparse,subprocess,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("--cook",type=Path,required=True);a=p.parse_args()
    exe=a.cook.resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="black-cooked-world-") as tmp:
        target=Path(tmp)/"box.bchar"
        source=ROOT/"tests/assets/interchange_corpus/khronos/Box/Box.glb"
        r=subprocess.run([str(exe),"cook-static",str(source),str(target)],capture_output=True,text=True,timeout=30)
        assert r.returncode==0,(r.stdout,r.stderr)
        r=subprocess.run([str(exe),"inspect-world",str(target)],capture_output=True,text=True,timeout=30)
        assert r.returncode==0 and "World part 0 triangles=12 low=-0.5,-0.5,-0.5 high=0.5,0.5,0.5" in r.stdout and "World totals: 1 parts 12 triangles" in r.stdout,(r.stdout,r.stderr)
        raw=target.read_bytes();target.write_bytes(raw[:32])
        r=subprocess.run([str(exe),"inspect-world",str(target)],capture_output=True,text=True,timeout=30)
        assert r.returncode==1 and "World totals:" not in r.stdout,(r.returncode,r.stdout,r.stderr)
    print("PASS independent Box world-space inspector and invalid cooked refusal")
if __name__=="__main__":main()
