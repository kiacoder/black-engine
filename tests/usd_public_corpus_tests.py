"""Pinned independent USD Working Group corpus, actual authoring CLI and cooked player."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

from pxr import Gf, Usd, UsdGeom

ROOT = Path(__file__).resolve().parents[1]
FIXTURES = ROOT / "tests/assets/interchange_usd_public"
BRIDGE = ROOT / "tools/usd_import_bridge.py"
COOK = ROOT / "tools/cook_geometry_cache.py"
PART = re.compile(r"^Part (.+) vertices=(\d+) triangles=(\d+) low=([^ ]+) high=(.+)$")


def check(ok, reason):
    if not ok:
        raise AssertionError(reason)


def command(*args, expected=0):
    p = subprocess.run([str(x) for x in args], capture_output=True, text=True, timeout=90)
    check(p.returncode == expected, f"{args[:2]}: exit {p.returncode} (expected {expected}) {p.stdout[-800:]} {p.stderr[-800:]}")
    return p.stdout, p.stderr


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def sdk_bounds(raw, codes):
    """Use direct authoring SDK world geometry; no importer code reused."""
    stage = Usd.Stage.Open(str(raw))
    check(stage and UsdGeom.GetStageUpAxis(stage) == "Y" and
          UsdGeom.GetStageMetersPerUnit(stage) == 1, "unexpected upstream units")
    check(stage.GetTimeCodesPerSecond() == 24, "unexpected upstream timeline")
    result = []
    for code in codes:
        xforms = UsdGeom.XformCache(Usd.TimeCode(code))
        decoded = {}
        for prim in stage.Traverse():
            if not prim.IsA(UsdGeom.Mesh):
                continue
            matrix = xforms.GetLocalToWorldTransform(prim)
            points = [matrix.Transform(Gf.Vec3d(*q)) for q in UsdGeom.Mesh(prim).GetPointsAttr().Get(code)]
            decoded[str(prim.GetPath())] = (
                tuple(min(p[k] for p in points) for k in range(3)),
                tuple(max(p[k] for p in points) for k in range(3)))
        result.append(decoded)
    return result


def bounds_from_native(exe, cache, seconds):
    stdout, _ = command(exe, "sample", cache, format(seconds, ".17g"))
    parts = {}
    for line in stdout.splitlines():
        m = PART.match(line)
        if m:
            name, vertices, triangles, low, high = m.groups()
            # Native glTF inspector prefixes the leaf node and suffixes its
            # primitive index. Recover the exact authored path, not a fuzzy
            # name match; these independent meshes each use one primitive.
            match = re.fullmatch(r"[^:]+:(/.+)/prim_0", name)
            check(match is not None, f"unexpected native part identity {name}")
            name = match.group(1)
            check(name not in parts, f"duplicate cooked source path {name}")
            parts[name] = (int(vertices), int(triangles),
                           tuple(float(v) for v in low.split(",")),
                           tuple(float(v) for v in high.split(",")))
    check(bool(parts), "native sample returned no parts")
    return parts


def qualify(asset, exe, inspector, work):
    src = FIXTURES / asset["file"]
    check(src.stat().st_size == asset["bytes"] and sha(src) == asset["sha256"],
          f"upstream fixture bytes changed: {src}")
    local = work / src.name
    shutil.copyfile(src, local)
    out = work / "snapshots"
    if asset["expected"] == "refuse":
        stdout, stderr = command(sys.executable, BRIDGE, local, "--all-samples", "--output", out, expected=2)
        check(asset["diagnostic"] in stdout + stderr, "expected specific unsupported-profile diagnosis")
        check(not out.exists() and sha(local) == asset["sha256"], "refusal mutated/published source")
        return {"asset": src.name, "result": "specific bounded refusal", "diagnostic": asset["diagnostic"]}
    refs = sdk_bounds(local, asset["codes"])
    command(sys.executable, BRIDGE, local, "--all-samples", "--output", out)
    meta = json.loads((out / "manifest.json").read_text(encoding="utf-8"))
    frames = meta["frames"]
    check(meta["source_sha256"] == asset["sha256"] and
          [f["time_code"] for f in frames] == asset["codes"], "source hash/event schedule mismatch")
    for f in frames:
        native, _ = command(inspector, "--parts", out / f["file"])
        for expected in (f"Parts: {asset['parts']}", f"Total vertices: {asset['vertices']}",
                         f"Total triangles: {asset['triangles']}"):
            check(expected in native, f"source/native geometry count mismatch: {expected}")
    cache = work / (src.stem + ".bgcache")
    command(sys.executable, COOK, out / "manifest.json", "--cache-exe", exe, "--output", cache)
    check(sha(local) == asset["sha256"], "source mutation")
    # Only temporary test copies are deleted, never the pinned original.
    local.unlink()
    shutil.rmtree(out)
    playback, _ = command(exe, "play", cache)
    check("SELF_CONTAINED_GEOMETRY_CACHE_PLAYBACK PASS" in playback, "source-free runtime failure")
    max_error = 0.0
    for frame, expected in zip(frames, refs):
        actual = bounds_from_native(exe, cache, frame["seconds"])
        check(actual.keys() == expected.keys(), f"native part identity mismatch: {actual.keys()}")
        check(sum(v[0] for v in actual.values()) == asset["vertices"], "cooked vertex count")
        check(sum(v[1] for v in actual.values()) == asset["triangles"], "cooked triangle count")
        for name, (low, high) in expected.items():
            a = actual[name]
            max_error = max(max_error, *(abs(x-y) for x,y in zip(a[2],low)), *(abs(x-y) for x,y in zip(a[3],high)))
    check(max_error < 2e-6, f"native SDK bounds parity exceeded tolerance: {max_error}")
    hashes = re.findall(r"Geometry position hash: (\d+)", playback)
    check(len(hashes) == len(frames) and len(set(hashes)) > 1, "expected real animated change")
    return {"asset": src.name, "result": "source-free native accepted",
            "sample_count": len(frames), "max_bounds_error_m": max_error,
            "cache_sha256": sha(cache), "position_hashes": hashes}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cache-exe", type=Path, required=True)
    p.add_argument("--inspector", type=Path, required=True)
    p.add_argument("--report", type=Path)
    args = p.parse_args()
    manifest = json.loads((FIXTURES / "MANIFEST.json").read_text(encoding="utf-8-sig"))
    report = []
    with tempfile.TemporaryDirectory(prefix="usd-public-corpus-") as tmp:
        for i, asset in enumerate(manifest["assets"]):
            work = Path(tmp) / str(i)
            work.mkdir()
            result = qualify(asset, args.cache_exe.resolve(strict=True), args.inspector.resolve(strict=True), work)
            report.append(result)
            print(json.dumps(result, sort_keys=True))
    if args.report:
        with args.report.open("x", encoding="utf-8") as f:
            json.dump(report, f, indent=2)
    print(f"PASS {len(report)} independent upstream USD corpus cases")


if __name__ == "__main__":
    main()
