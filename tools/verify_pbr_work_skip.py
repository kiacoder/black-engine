"""Native normal/emissive work-skip parity, isolated process per shader."""
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile

exe=Path(sys.argv[1]).resolve()
api=sys.argv[2]
preset=sys.argv[3] if len(sys.argv)>3 else "smoke"
w,h=(640,360) if preset=="smoke" else (1920,1080)
with tempfile.TemporaryDirectory(prefix="black-pbr-") as tmp:
    for mode in (0,1):
        subprocess.run([str(exe),api,preset,str(mode)],cwd=tmp,check=True,timeout=180)
    root=Path(tmp)/"Testing/PbrWorkBenchmark"
    for name in ("opaque","masked","sunoff","zeroLux"):
        a,b=[(root/f"{api}_{preset}_{name}_{m}.rgba").read_bytes() for m in (0,1)]
        if len(a)!=w*h*4 or len(b)!=len(a):
            raise RuntimeError("Invalid RGBA extent")
        if a!=b:
            delta=[abs(x-y) for x,y in zip(a,b)]
            raise RuntimeError(f"{name} mismatch max={max(delta)} MAE={sum(delta)/len(delta)}")
        print("BEP011 exact",name,hashlib.sha256(a).hexdigest(),flush=True)
