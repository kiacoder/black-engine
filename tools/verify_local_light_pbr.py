import hashlib
from pathlib import Path
import subprocess
import tempfile
import sys
exe=Path(sys.argv[1]).resolve()
api=sys.argv[2]
preset=sys.argv[3] if len(sys.argv)>3 else "smoke"
with tempfile.TemporaryDirectory(prefix="black-local-light-") as tmp:
    for mode in range(3):
        subprocess.run([str(exe),api,preset,str(mode)],cwd=tmp,check=True,timeout=180)
    root=Path(tmp)/"Testing/LocalLightPbr"
    for name in ("empty","cleared","lit","lit_edit","moved","moved_edit","masked","masked_edit"):
        a,b=[(root/f"{name}_{mode}.rgba").read_bytes() for mode in (1,2)]
        if a!=b:
            diffs=[abs(x-y) for x,y in zip(a,b)]
            raise RuntimeError(f"{name} pixel mismatch channels={sum(x!=0 for x in diffs)} max={max(diffs)}")
        if name in ("empty","cleared") and a!=(root/f"{name}_0.rgba").read_bytes():
            raise RuntimeError("No-light compatibility mismatch")
        print("BEP016 exact RGBA",name,hashlib.sha256(a).hexdigest(),flush=True)
