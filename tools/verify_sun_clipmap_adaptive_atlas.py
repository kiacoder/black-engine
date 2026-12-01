"""Compare adaptive atlas growth/shrink with fixed capacity and full reference."""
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
with tempfile.TemporaryDirectory(prefix="black-adaptive-") as tmp:
    for mode in (1,2):
        dirs=[]
        for cache,alias,demand,persistent,adaptive in ((0,0,0,0,0),(1,1,1,1,0),(1,1,1,1,1)):
            cwd=Path(tmp)/f"{mode}_{cache}_{persistent}_{adaptive}";cwd.mkdir()
            subprocess.run([str(exe),api,preset,str(mode),str(cache),str(cache),dense,str(cache),"1","populated",str(alias),str(demand),str(persistent),str(adaptive)],cwd=cwd,check=True,timeout=180,env=env)
            dirs.append(cwd/"Testing/PopulatedPan")
        for i in [str(i) for i in range(14)]+["pressure0","pressure12","pressure24","pressure25","shrink"]:
            frames=[(d/f"{i}.rgba16f").read_bytes() for d in dirs]
            if any(f!=frames[0] for f in frames[1:]):
                raise RuntimeError(f"Adaptive atlas mismatch mode={mode} track={i}")
            print("BEP037D exact HDR",mode,i,flush=True)
