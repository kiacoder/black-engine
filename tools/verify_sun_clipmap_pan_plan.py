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
with tempfile.TemporaryDirectory(prefix="black-clipmap-pan-") as tmp:
    for mode in (1,2):
        dirs=[]
        for pan in (0,1):
            cwd=Path(tmp)/f"{mode}_{pan}";cwd.mkdir()
            subprocess.run([str(exe),api,preset,str(mode),"1","1",dense,str(pan)],cwd=cwd,check=True,timeout=180,env=env)
            dirs.append(cwd/"Testing/LiveSunShadows")
        for name in [str(i) for i in range(19)]+["animated","pan"]:
            a,b=[(d/f"{name}.rgba16f").read_bytes() for d in dirs]
            if a!=b:raise RuntimeError(f"Pan-plan HDR mismatch mode={mode} track={name}")
            print("BEP034 exact pan-plan HDR",mode,name,hashlib.sha256(a).hexdigest(),flush=True)
