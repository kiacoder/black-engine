import hashlib
from pathlib import Path
import subprocess
import tempfile
import sys
exe=Path(sys.argv[1]).resolve()
api=sys.argv[2]
preset=sys.argv[3] if len(sys.argv)>3 else "smoke"
with tempfile.TemporaryDirectory(prefix="black-light-ordered-") as tmp:
    dirs=[]
    for policy in (0,1):
        cwd=Path(tmp)/str(policy);cwd.mkdir()
        subprocess.run([str(exe),api,preset,"2",str(policy)],cwd=cwd,check=True,timeout=180)
        dirs.append(cwd/"Testing/LocalLightPbr")
    for name in ("empty_2","lit_2","moved_2","masked_2","cleared_2","lit_edit_2","moved_edit_2","masked_edit_2","dynamic_camera","dynamic_light"):
        a,b=[(d/f"{name}.rgba").read_bytes() for d in dirs]
        if a!=b:raise RuntimeError(f"Ordered update mismatch: {name}")
        print("BEP017 exact RGBA",name,hashlib.sha256(a).hexdigest(),flush=True)
