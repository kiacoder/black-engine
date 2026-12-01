import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
exe=Path(sys.argv[1]).resolve()
api=sys.argv[2]
preset=sys.argv[3] if len(sys.argv)>3 else "smoke"
clipmap=len(sys.argv)>4 and sys.argv[4]=="clipmap"
env=dict(os.environ,BLACK_ENGINE_SUN_SHADOW_CLIPMAP="1" if clipmap else "0")
with tempfile.TemporaryDirectory(prefix="black-shadow-cache-") as tmp:
    for mode in (1,2):
        dirs=[]
        for cache in (0,1):
            cwd=Path(tmp)/f"{mode}_{cache}";cwd.mkdir()
            subprocess.run([str(exe),api,preset,str(mode),str(cache)],cwd=cwd,check=True,timeout=180,env=env)
            dirs.append(cwd/"Testing/LiveSunShadows")
        for name in [str(i) for i in range(19 if clipmap else 16)]+["animated"]:
            a,b=[(d/f"{name}.rgba16f").read_bytes() for d in dirs]
            if a!=b:raise RuntimeError(f"Cache HDR mismatch mode={mode} track={name}")
            print("BEP027 exact cached HDR",mode,name,hashlib.sha256(a).hexdigest(),flush=True)
