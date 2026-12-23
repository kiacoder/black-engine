"""Independently authored upstream HDF5 fixture boundary, extracted from pinned SDK."""
import argparse,hashlib,subprocess,tarfile,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
FIXTURES={"cube.abc":"3b4ddc119374762fb24889fc4b3dda4336c5e0d51e9278ac5b6418f201f20d3f",
          "xforms.abc":"4a6ed1c0db19a025a784e78d9425dd4d9e9077278c99275982ae9ccdfab04050"}
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("--cache",type=Path,required=True);a=p.parse_args()
    exe=a.cache.resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="abc-upstream-hdf5-") as tmp,tarfile.open(ROOT/"engine/alembic_vendor/alembic-1.8.13.tar.gz","r:gz") as archive:
        root=Path(tmp)
        for name,digest in FIXTURES.items():
            src=root/name;out=root/(name+".bgcache")
            data=archive.extractfile("alembic-1.8.13/prman/Tests/testdata/"+name).read()
            assert hashlib.sha256(data).hexdigest()==digest and data[:8]==b"\x89HDF\r\n\x1a\n"
            src.write_bytes(data)
            for existing in (False,True):
                if existing:out.write_bytes(b"existing destination")
                r=subprocess.run([str(exe),"alembic-cook",str(src),str(out)],capture_output=True,text=True,timeout=20)
                assert r.returncode==1 and ("overwrite" if existing else "not HDF5") in r.stdout+r.stderr,(r.returncode,r.stdout,r.stderr)
                assert hashlib.sha256(src.read_bytes()).hexdigest()==digest
                assert (out.read_bytes()==b"existing destination") if existing else not out.exists()
            print("PASS upstream HDF5 refused without overwrite",name,digest,flush=True)
if __name__=="__main__":main()
