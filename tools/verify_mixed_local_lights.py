import hashlib
import math
import struct
from pathlib import Path
import subprocess
import sys
import tempfile
exe=Path(sys.argv[1]).resolve()
api=sys.argv[2]
preset=sys.argv[3] if len(sys.argv)>3 else "smoke"
w,h=(641,361) if preset=="smoke" else (1920,1080)
with tempfile.TemporaryDirectory(prefix="black-mixed-light-") as tmp:
    dirs=[]
    for mode in (0,1,2):
        cwd=Path(tmp)/str(mode);cwd.mkdir()
        subprocess.run([str(exe),api,preset,str(mode)],cwd=cwd,check=True,timeout=180)
        dirs.append(cwd/"Testing/MixedLocalLights")
    for track in range(4):
        for ext,bpp in (("rgba",4),("rgba16f",8)):
            a,b=[(d/f"{track}.{ext}").read_bytes() for d in dirs[1:]]
            if len(a)!=w*h*bpp or a!=b:raise RuntimeError(f"{track} {ext} exact parity failed")
            if track in (0,3) and a!=(dirs[0]/f"{track}.{ext}").read_bytes():
                raise RuntimeError(f"{track} {ext} legacy parity failed")
            if ext=="rgba16f":
                vals=struct.iter_unpack("<eeee",a)
                peak=0
                for r,g,b,alpha in vals:
                    if not all(map(math.isfinite,(r,g,b,alpha))):raise RuntimeError("Nonfinite HDR")
                    peak=max(peak,r,g,b)
                print("BEP021 linear peak",track,peak,flush=True)
            print("BEP021 exact",track,ext,hashlib.sha256(a).hexdigest(),flush=True)
