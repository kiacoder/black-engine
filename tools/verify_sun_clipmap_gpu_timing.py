"""Serial-matched GPU timing and exact HDR parity; separate subprocesses."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
exe=Path(sys.argv[1]).resolve()
api=sys.argv[2]
preset=sys.argv[3] if len(sys.argv)>3 else "smoke"
dense=sys.argv[4] if len(sys.argv)>4 else "256"
env=dict(os.environ,BLACK_ENGINE_SUN_SHADOW_CLIPMAP="1",BLACK_ENGINE_GPU_SHADOW_TIMING="1",BLACK_ENGINE_DISABLE_GPU_TIMESTAMPS="0")
cases=[("full_color",0,0,0,0,0,0),("full_depth",0,0,0,0,0,1),
       ("incremental_depth",1,1,1,0,0,1),("persistent_depth",1,1,1,1,1,1)]
with tempfile.TemporaryDirectory(prefix="black-shadow-timing-") as tmp:
    for mode in (1,2):
        dirs=[]
        for name,cache,alias,demand,persistent,adaptive,depth in cases:
            cwd=Path(tmp)/f"{mode}_{name}";cwd.mkdir()
            print("BEP039 case",name,"api",api,"mode",mode,flush=True)
            result=subprocess.run([str(exe),api,preset,str(mode),str(cache),str(cache),dense,str(cache),"1","populated",str(alias),str(demand),str(persistent),str(adaptive),str(depth)],cwd=cwd,check=True,timeout=180,env=env,capture_output=True,text=True)
            print(result.stdout,flush=True)
            if result.stdout.count("BEP039 gpu_samples=24 ")!=1:
                raise RuntimeError("Missing timed sample set")
            dirs.append(cwd/"Testing/PopulatedPan")
        for i in [str(i) for i in range(14)]+["pressure0","pressure12","pressure24","pressure25","shrink"]:
            frames=[(d/f"{i}.rgba16f").read_bytes() for d in dirs]
            if any(f!=frames[0] for f in frames[1:]):
                raise RuntimeError(f"Timing HDR mismatch mode={mode} track={i}")
        print("BEP039 HDR exact 57 comparisons",flush=True)
