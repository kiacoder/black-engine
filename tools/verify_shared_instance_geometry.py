"""Native shared instance parity across moving camera, cuts and affine transforms."""
import csv
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile

exe=Path(sys.argv[1]).resolve()
api=sys.argv[2]
with tempfile.TemporaryDirectory(prefix="black-shared-") as tmp:
    captures=[]
    for policy in (0,3):
        env=os.environ.copy()
        for flag in ("INCREMENTAL_GEOMETRY_REFIT","SPARSE_GEOMETRY_REFIT","ORDERED_GEOMETRY_REFIT","TEST_ORDERED_RECOVERY"):
            env["BLACK_ENGINE_"+flag]="0"
        env["BLACK_ENGINE_TEST_SHARED_INSTANCE_PARITY"]="1"
        env["BLACK_ENGINE_FAST_GEOMETRY_BUILD"]="1"
        subprocess.run([str(exe),api,"smoke","instances",str(policy),"moving"],
                       cwd=tmp,env=env,check=True,timeout=120)
        stem=Path(tmp)/"Testing"/"GeometryBenchmark"/f"{api}_smoke_moving_instances_{policy}"
        raw=stem.with_suffix(".rgba").read_bytes()
        if len(raw)!=4*640*360*4:
            raise RuntimeError("Unexpected capture size")
        with stem.with_suffix(".csv").open(newline="") as f:
            rows=list(csv.DictReader(f))
        if len(rows)!=16:
            raise RuntimeError("Incomplete measured samples")
        for r in rows:
            if int(r["shared_active"])!=int(policy==3):
                raise RuntimeError("Unexpected path")
            if policy==3:
                if not 0<int(r["visible_instances"])<int(r["entities"]):
                    raise RuntimeError("Instance culling not exercised")
                if int(r["shared_bytes"])*int(r["entities"])!=int(r["expanded_bytes"]):
                    raise RuntimeError("Shared geometry accounting")
        captures.append(raw)
    if captures[0]!=captures[1]:
        raise RuntimeError("Shared instance output differs from unculled reference")
    print("BEP008 four exact RGBA captures",hashlib.sha256(captures[0]).hexdigest())
