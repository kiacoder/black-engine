#!/usr/bin/env python3
"""Real editor registry acceptance; no fake converter or mocked native playback."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
ASSETS=ROOT/"tests/assets"
EDITOR=ROOT/"tools/scene_asset_editor.py"

def sha(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()

def run(argv, expected=0, json_result=False):
    p=subprocess.run([str(x) for x in argv],capture_output=True,text=True,timeout=240)
    if p.returncode!=expected:
        raise AssertionError(f"expected exit {expected}, observed {p.returncode}: {p.stdout[-4000:]} {p.stderr[-4000:]}")
    if json_result:
        return json.loads(p.stdout)
    return p.stdout

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cache",type=Path,required=True)
    p.add_argument("--blender",type=Path)
    p.add_argument("--blender-source-dir",type=Path)
    p.add_argument("--cook",type=Path)
    p.add_argument("--player",type=Path)
    p.add_argument("--receipt",type=Path)
    p.add_argument("--strict-tests",action="store_true",help="require actual strict Linux imports; Windows refusal")
    a=p.parse_args()
    cache=a.cache.resolve(strict=True)
    if a.blender:
        assert all((a.blender_source_dir,a.cook,a.player))
    evidence={}
    with tempfile.TemporaryDirectory(prefix="black-editor-actual-") as tmp:
        base=Path(tmp);project=base/"project";project.mkdir();store=base/"registry"
        def call(cmd,name,*args,expected=0):
            return run([sys.executable,EDITOR,"--store",store,cmd,name,*args],expected,True)
        def resolve(name):
            r=call("resolve",name)
            assert Path(r["path"]).is_file()
            return r
        def status(name,tools):
            return call("status",name,"--project-root",project,*tools)
        def playback(path,kind):
            if kind=="blend":
                run([a.player.resolve(strict=True),path])
            else:
                run([cache,"stream-play",path])
        def cycle(name,source,edit,tools,opts=(),kind="cache",dep=None):
            psource=project/source
            original=psource.read_bytes()
            first=call("import",name,"--source",source,"--project-root",project,
                       "--trusted-local-project",*tools,*opts)
            assert first["status"]=="imported" and first["generation"]==1
            r1=resolve(name); h1=sha(r1["path"]); playback(r1["path"],kind)
            assert sha(psource)==hashlib.sha256(original).hexdigest()
            assert status(name,tools)["status"]=="current",status(name,tools)
            noop=call("reimport",name,"--project-root",project,"--trusted-local-project",*tools)
            assert noop["status"]=="unchanged" and noop["generation"]==r1["generation"]
            edit()
            changed=status(name,tools)
            assert changed["status"]=="stale",changed
            if dep:
                assert any(dep in x for x in changed["reasons"]),changed
            second=call("reimport",name,"--project-root",project,"--trusted-local-project",*tools)
            assert second["status"]=="reimported" and second["generation"]==2
            r2=resolve(name); h2=sha(r2["path"]); playback(r2["path"],kind)
            assert r1["asset_id"]==r2["asset_id"] and r1["revision"]!=r2["revision"] and h1!=h2
            assert sha(r1["path"])==h1
            if kind=="blend":
                assert r1["overlay_fingerprint"]==h1 and r2["overlay_fingerprint"]==h2
                assert r1["overlay_path"]!=r2["overlay_path"]
                # Store an isolated test marker in the prior overlay namespace;
                # native .bedit validation is a separate editor-session gate.
                overlay1=Path(r1["overlay_path"]);overlay1.write_bytes(b"test-owned previous revision overlay")
                assert not Path(r2["overlay_path"]).exists()
            valid=psource.read_bytes()
            psource.write_bytes(b"not an interchange file")
            fail=call("reimport",name,"--project-root",project,"--trusted-local-project",*tools,expected=2)
            assert fail["status"]=="refused"
            assert resolve(name)==r2 and sha(r2["path"])==h2
            psource.write_bytes(valid)
            assert status(name,tools)["status"]=="current",status(name,tools)
            hist=call("history",name)
            assert len(hist["revisions"])==2 and hist["asset_id"]==r1["asset_id"]
            back=call("rollback",name,r1["revision"])
            assert back["revision"]==r1["revision"] and back["generation"]==3
            assert sha(resolve(name)["path"])==h1 and status(name,tools)["status"]=="stale"
            playback(resolve(name)["path"],kind)
            if kind=="blend":
                rr=resolve(name)
                assert rr["overlay_fingerprint"]==h1 and rr["overlay_path"]==r1["overlay_path"]
                assert Path(rr["overlay_path"]).read_bytes()==b"test-owned previous revision overlay"
            forward=call("rollback",name,r2["revision"])
            assert forward["generation"]==4 and status(name,tools)["status"]=="current"
            # Verify cooked integrity upon resolve, and recover via prior revision.
            path2=Path(resolve(name)["path"]);cooked2=path2.read_bytes()
            path2.write_bytes(b"corrupted test-owned cooked revision")
            assert call("resolve",name,expected=2)["status"]=="refused"
            assert status(name,tools)["status"]=="stale",status(name,tools)
            call("rollback",name,r1["revision"])
            playback(resolve(name)["path"],kind)
            path2.write_bytes(cooked2)
            call("rollback",name,r2["revision"])
            assert status(name,tools)["status"]=="current",status(name,tools)
            psource.unlink()
            assert status(name,tools)["status"]=="stale",status(name,tools)
            playback(resolve(name)["path"],kind)
            evidence[name]={"identity_stable":True,"initial_cooked_sha256":h1,"updated_cooked_sha256":h2,
                            "dependency_reasons":changed["reasons"],"history_revisions":2,
                            "no_op":True,"malformed_refused":True,"rollback":True,
                            "corrupt_resolve_refused":True,"source_free_replay":True,
                            "revision_bound_overlay_namespace":kind=="blend"}
            print(f"PASS {name} {h1[:12]} -> {h2[:12]} {changed['reasons']}",flush=True)
        composition=project/"composition"
        shutil.copytree(ASSETS/"interchange_usd/composition",composition)
        sibling=composition/"models/triangle.usda"
        def layer_edit():
            text=sibling.read_text()
            assert "(1, 0, 0)" in text
            sibling.write_text(text.replace("(1, 0, 0)","(3, 0, 0)"),encoding="utf-8")
        cycle("usd-layer","composition/composed.usda",layer_edit,("--cache",cache),dep="triangle.usda")
        texture=project/"textures"
        shutil.copytree(ASSETS/"interchange_usd/textures",texture)
        image=texture/"lib/images/base.png"
        def texture_edit():
            from PIL import Image
            with Image.open(image) as x:
                img=x.convert("RGBA")
            r,g,b,al=img.getpixel((0,0));img.putpixel((0,0),(255-r,255-g,255-b,al));img.save(image)
        cycle("usd-texture","textures/stage_textured.usda",texture_edit,("--cache",cache),dep="base.png")
        abc=project/"asset.abc"
        shutil.copy2(ASSETS/"interchange_alembic/visibility_sdk.abc",abc)
        cycle("alembic","asset.abc",lambda:shutil.copy2(ASSETS/"interchange_alembic/blender_concave_facesets.abc",abc),("--cache",cache))
        if a.blender:
            blend=project/"asset.blend"
            shutil.copy2(a.blender_source_dir/"pbr.blend",blend)
            tools=("--blender",a.blender.resolve(strict=True),"--cook",a.cook.resolve(strict=True),"--player",a.player.resolve(strict=True))
            cycle("blender","asset.blend",lambda:shutil.copy2(a.blender_source_dir/"evaluated.blend",blend),tools,("--mode","static"),kind="blend")
            rig=project/"rig.blend"
            shutil.copy2(a.blender_source_dir/"multiskin.blend",rig)
            cycle("blender-rig","rig.blend",lambda:shutil.copy2(a.blender_source_dir/"multirig.blend",rig),tools,("--mode","animated"),kind="blend")

        if a.strict_tests:
            strict_cases=[("strict-usd","strict.usdz",ASSETS/"interchange_usd/stage_animated.usdz"),
                          ("strict-abc","strict.abc",ASSETS/"interchange_alembic/visibility_sdk.abc")]
            for name,relative,original in strict_cases:
                src=project/relative;shutil.copy2(original,src);source_hash=sha(src)
                opts=("--all-samples",) if relative.endswith(".usdz") else ()
                r=call("import",name,"--source",relative,"--project-root",project,
                       "--strict-isolation","--cache",cache,*opts,expected=2 if os.name=="nt" else 0)
                assert sha(src)==source_hash
                if os.name=="nt":
                    assert r["status"]=="refused"
                    assert call("resolve",name,expected=2)["status"]=="refused"
                    evidence[name]={"strict_refused_unsupported_windows":True,"no_active_revision":True}
                else:
                    assert r["status"]=="imported"
                    assert call("history",name)["recipe"]["trust"]=="strict"
                    src.unlink()
                    playback(resolve(name)["path"],"cache")
                    evidence[name]={"strict_import":True,"source_free_replay":True,"cooked_sha256":sha(resolve(name)["path"])}
                print(f"PASS {name} explicit strict route",flush=True)
    if a.receipt:
        a.receipt.write_text(json.dumps(evidence,indent=2,sort_keys=True)+"\n",encoding="utf-8")
    print(f"PASS {len(evidence)} real editor lifecycle scenarios")
if __name__=="__main__":
    main()
