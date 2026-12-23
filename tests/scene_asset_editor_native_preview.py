#!/usr/bin/env python3
"""Actual native Blender revision/rollback editor handoff and raster oracle (Windows)."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys

ROOT=Path(__file__).resolve().parents[1]
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ("blender","source-dir","cook","player","preview","output"):
        parser.add_argument("--"+name,type=Path,required=True)
    parser.add_argument("--backend",choices=("vulkan","d3d12"),default="vulkan")
    a=parser.parse_args()
    out=a.output.absolute()
    out.mkdir(exist_ok=False)
    project=out/"project";project.mkdir()
    store=out/"registry"
    fixtures=a.source_dir.resolve(strict=True)
    tools=["--blender",str(a.blender.resolve(strict=True)),"--cook",str(a.cook.resolve(strict=True)),
           "--player",str(a.player.resolve(strict=True))]
    preview=a.preview.resolve(strict=True)
    def cli(*args):
        p=subprocess.run([sys.executable,str(ROOT/"tools/scene_asset_editor.py"),"--store",str(store),
                          *map(str,args)],capture_output=True,text=True,timeout=240)
        if p.returncode:raise RuntimeError(p.stdout+p.stderr)
        return json.loads(p.stdout)
    def capture(label,d):
        dest=out/label
        args=[str(preview),"--asset",d["path"],"--editor",d["overlay_path"],"--pbr",
              "--"+a.backend,"--cpu-skin","--verify",str(dest)]
        env=os.environ.copy();env["BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS"]="1";env["BLACK_ENGINE_D3D12_OFFLINE_SHADERS"]="1"
        p=subprocess.run(args,capture_output=True,text=True,timeout=240,env=env)
        (out/(label+".log")).write_text(p.stdout+p.stderr,encoding="utf-8")
        if p.returncode:raise RuntimeError(p.stdout+p.stderr)
        result={f.name:hashlib.sha256(f.read_bytes()).hexdigest() for f in dest.glob("*.ppm")}
        assert len(result)==3,result
        return result
    src=project/"rig.blend"
    shutil.copy2(fixtures/"multiskin.blend",src)
    cli("import","character","--project-root",project,"--source","rig.blend",
        "--trusted-local-project","--mode","animated",*tools)
    r1=cli("resolve","character")
    h1=capture("original",r1)
    shutil.copy2(fixtures/"multirig.blend",src)
    cli("reimport","character","--project-root",project,"--trusted-local-project",*tools)
    r2=cli("resolve","character")
    h2=capture("reimported",r2)
    assert r1["asset_id"]==r2["asset_id"] and r1["overlay_path"]!=r2["overlay_path"]
    assert r1["cooked_sha256"]!=r2["cooked_sha256"] and h1!=h2
    src.unlink()
    cli("rollback","character",r1["revision"])
    r3=cli("resolve","character")
    assert r3["overlay_path"]==r1["overlay_path"]
    h3=capture("rollback-source-removed",r3)
    assert h1==h3
    result={"backend":a.backend,"source_removed":True,"asset_identity_stable":True,
            "original":h1,"reimported":h2,"rollback":h3,"rollback_pixels_bit_exact":True,
            "distinct_cooked_hashes":[r1["cooked_sha256"],r2["cooked_sha256"]]}
    (out/"receipt.json").write_text(json.dumps(result,indent=2)+"\n",encoding="utf-8")
    print(json.dumps(result))
if __name__=="__main__":
    main()
