"""BEP007 native parity gate: four modes and failed staging recovery."""
import csv
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile

exe=Path(sys.argv[1]).resolve()
api=sys.argv[2]
with tempfile.TemporaryDirectory(prefix="black-refit-") as tmp:
    root=Path(tmp)
    captures=[]
    upload_totals=[]
    for mode in (0,1,2,3):
        env=os.environ.copy()
        env["BLACK_ENGINE_FAST_GEOMETRY_BUILD"]="1"
        env["BLACK_ENGINE_INCREMENTAL_GEOMETRY_REFIT"]="1" if mode else "0"
        env["BLACK_ENGINE_SPARSE_GEOMETRY_REFIT"]="1" if mode>=2 else "0"
        env["BLACK_ENGINE_ORDERED_GEOMETRY_REFIT"]="1" if mode==3 else "0"
        env["BLACK_ENGINE_TEST_ORDERED_UPLOAD_FAIL"]="0"
        env["BLACK_ENGINE_TEST_ORDERED_RECOVERY"]="1"
        env["BLACK_ENGINE_D3D12_OFFLINE_SHADERS"]="1"
        subprocess.run([str(exe),api,"smoke","instances","1","moving"],
                       cwd=root,env=env,check=True,timeout=120)
        stem=root/"Testing"/"GeometryBenchmark"/(api+"_smoke_moving_instances_1"+("_refit" if mode else "")+("_sparse" if mode>=2 else "")+("_ordered" if mode==3 else ""))
        raw=stem.with_suffix(".rgba").read_bytes()
        if len(raw)!=640*360*4:
            raise RuntimeError("Unexpected capture size")
        with stem.with_suffix(".csv").open(newline="") as f:
            rows=list(csv.DictReader(f))
        if len(rows)!=16:
            raise RuntimeError("Incomplete measured frames")
        for i,row in enumerate(rows):
            if int(row["refit_count"])!=(i+7 if mode else 0):
                raise RuntimeError("Unexpected refit count")
            if mode and not (0<int(row["refit_clusters"])<int(row["clusters"]) and int(row["refit_upload_bytes"])>0):
                raise RuntimeError("Missing sparse refit diagnostics")
            if mode>=2 and int(row["refit_ranges"])<=0:
                raise RuntimeError("Sparse upload not exercised")
            if int(row["refit_ordered"])!=int(mode==3):
                raise RuntimeError("Unexpected ordered path")
            if mode==3 and int(row["refit_wait_ns"])!=0:
                raise RuntimeError("Explicit geometry wait was not eliminated")
        upload_totals.append(sum(int(r["refit_upload_bytes"]) for r in rows))
        captures.append(raw)
    if not captures[0]==captures[1]==captures[2]==captures[3]:
        raise RuntimeError("Final moved frame differs")
    if not 0<upload_totals[2]==upload_totals[3]<upload_totals[1]:
        raise RuntimeError("Sparse upload failed to reduce bytes")
    print("BEP007 exact moved-frame RGBA SHA256:",hashlib.sha256(captures[0]).hexdigest(),
          "full bytes",upload_totals[1],"sparse bytes",upload_totals[2])
