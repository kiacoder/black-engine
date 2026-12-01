import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
exe=Path(sys.argv[1]).resolve()
api=sys.argv[2]
preset=sys.argv[3] if len(sys.argv)>3 else "smoke"
dense=sys.argv[4] if len(sys.argv)>4 else "256"
env=dict(os.environ,BLACK_ENGINE_SUN_SHADOW_CLIPMAP="1")
with tempfile.TemporaryDirectory(prefix="black-clipmap-plan-") as tmp:
    for mode in (1,2):
        dirs=[]
        for fast in (0,1):
            cwd=Path(tmp)/f"{mode}_{fast}";cwd.mkdir()
            subprocess.run([str(exe),api,preset,str(mode),"1",str(fast),dense],cwd=cwd,check=True,timeout=180,env=env)
            dirs.append(cwd/"Testing/LiveSunShadows")
        for name in [str(i) for i in range(19)]+["animated"]:
            a,b=[(d/f"{name}.rgba16f").read_bytes() for d in dirs]
            if a!=b:raise RuntimeError(f"Fast-plan HDR mismatch mode={mode} track={name}")
            print("BEP033 exact fast-plan HDR",mode,name,hashlib.sha256(a).hexdigest(),flush=True)
