"""Compare hierarchical demand with its matching cache/alias baseline."""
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
with tempfile.TemporaryDirectory(prefix="black-demand-") as tmp:
    for mode in (1,2):
        dirs=[]
        for cache,alias,demand in ((0,0,0),(0,0,1),(1,1,0),(1,1,1)):
            cwd=Path(tmp)/f"{mode}_{cache}_{alias}_{demand}";cwd.mkdir()
            subprocess.run([str(exe),api,preset,str(mode),str(cache),str(cache),dense,str(cache),"1","populated",str(alias),str(demand)],cwd=cwd,check=True,timeout=180,env=env)
            dirs.append(cwd/"Testing/PopulatedPan")
        for i in range(10):
            frames=[(d/f"{i}.rgba16f").read_bytes() for d in dirs]
            if any(f!=frames[0] for f in frames[1:]):
                raise RuntimeError(f"Demand mismatch mode={mode} track={i}")
            print("BEP037B exact HDR",mode,i,flush=True)
