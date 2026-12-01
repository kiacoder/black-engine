import hashlib
from pathlib import Path
import subprocess
import tempfile
import sys
exe=Path(sys.argv[1]).resolve()
api=sys.argv[2]
preset=sys.argv[3] if len(sys.argv)>3 else "smoke"
with tempfile.TemporaryDirectory(prefix="black-adaptive-light-") as tmp:
    dirs=[]
    transforms=(0,1) if len(sys.argv)>4 and sys.argv[4]=="transform" else (0,)
    for transform in transforms:
        for mode in (1,2,3):
            cwd=Path(tmp)/f"{mode}_{transform}";cwd.mkdir()
            subprocess.run([str(exe),api,preset,str(mode),str(transform)],cwd=cwd,check=True,timeout=180)
            dirs.append(cwd/"Testing/AdaptiveLights")
    for track in range(10):
        captures=[(d/f"{track}.rgba").read_bytes() for d in dirs]
        a=captures[0]
        if any(a!=b for b in captures[1:]):raise RuntimeError(f"Adaptive output mismatch {track}")
        print("BEP018 exact RGBA",track,hashlib.sha256(a).hexdigest(),flush=True)
