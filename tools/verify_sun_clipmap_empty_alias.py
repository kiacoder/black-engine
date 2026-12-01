"""Compare exact empty-tile aliasing with full resident reference."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()
api = sys.argv[2]
preset = sys.argv[3] if len(sys.argv) > 3 else "smoke"
dense = sys.argv[4] if len(sys.argv) > 4 else "256"
env = dict(os.environ, BLACK_ENGINE_SUN_SHADOW_CLIPMAP="1")
with tempfile.TemporaryDirectory(prefix="black-empty-alias-") as tmp:
    for mode in (1, 2):
        dirs = []
        for cache, fast, pan, alias in ((0,0,0,0), (0,0,0,1), (1,1,1,1)):
            cwd = Path(tmp) / f"{mode}_{cache}_{alias}"
            cwd.mkdir()
            subprocess.run([str(exe), api, preset, str(mode), str(cache),
                            str(fast), dense, str(pan), "1", "populated", str(alias)],
                           cwd=cwd, check=True, timeout=180, env=env)
            dirs.append(cwd / "Testing/PopulatedPan")
        for i in range(10):
            images = [(d / f"{i}.rgba16f").read_bytes() for d in dirs]
            if images[0] != images[1] or images[0] != images[2]:
                raise RuntimeError(f"Empty alias HDR mismatch mode={mode} track={i}")
            print("BEP037 exact full/aliased/cached HDR", mode, i, flush=True)
