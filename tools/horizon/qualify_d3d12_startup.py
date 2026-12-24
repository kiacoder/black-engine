"""Native Project Horizon D3D12 startup regression (requires local v63 assets).
Run on an otherwise idle Windows GPU; no dependencies beyond Python 3.
The default startup limit is the original 55 s timeout, not a longer retry.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import time

FLAG = "BLACK_ENGINE_D3D12_OFFLINE_SHADERS"


def capture(exe: Path, directory: Path, mode: str | None,
            clear_sky: bool, budget: float, gpu: str) -> dict:
    directory.mkdir()
    target = directory / "capture.ppm"
    log = directory / "project_horizon_boot.log"
    env = dict(os.environ)
    env.pop(FLAG, None)
    if mode is not None:
        env[FLAG] = mode
    env.pop("BLACK_ENGINE_D3D12_VERIFY_OFFLINE_SHADERS", None)
    env.pop("BLACK_HORIZON_PLAYABLE_REMASTER", None)
    env.update(
        BLACK_ENGINE_DEMO="project_horizon",
        BLACK_ENGINE_BACKEND="d3d12",
        BLACK_ENGINE_GPU=gpu,
        BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS="1",
        BLACK_HORIZON_CLOUDS_OFF="1" if clear_sky else "0",
        BLACK_HORIZON_CLOUDS_CAPTURE=str(target),
        BLACK_HORIZON_CAPTURE_SECONDS="0",
    )
    start = time.monotonic()
    p = subprocess.Popen([str(exe)], cwd=directory, env=env)
    try:
        code = p.wait(timeout=budget)
    except subprocess.TimeoutExpired:
        p.kill()
        p.wait()
        code = "timeout"
    elapsed = time.monotonic() - start
    text = log.read_text(encoding="utf-8", errors="replace") if log.exists() else ""
    init = re.search(r"RENDERER init ok elapsed_ms=([0-9.eE+-]+)", text)
    load = re.search(r"LOAD ok .* elapsed_ms=([0-9.eE+-]+)", text)
    stats = re.search(
        r"SHADER_STARTUP phase=renderer_init offline_hits=(\d+) online_compiles=(\d+)"
        r" online_ms=([0-9.eE+-]+)", text,
    )
    effective = "0" if mode == "0" else "1"
    if (
        code != 0
        or elapsed > budget
        or not target.is_file()
        or not init
        or not load
        or not stats
        or "RENDERER init begin offline=" + effective not in text
        or (effective == "1" and int(stats[1]) == 0)
        or (effective == "0" and (int(stats[1]) != 0 or int(stats[2]) == 0))
        or "FIRST_RENDER ok" not in text
        or "CLOUD PROOF complete" not in text
    ):
        raise RuntimeError(f"{directory.name}: exit={code}, elapsed={elapsed:.3f}s\n{text}")
    ppm = target.read_bytes()
    # Do not accept an empty or truncated capture.
    header = re.match(rb"P6\n(\d+) (\d+)\n255\n", ppm)
    if not header or len(ppm) != header.end() + 3 * int(header[1]) * int(header[2]):
        raise RuntimeError(f"{directory.name}: incomplete capture")
    return {
        "elapsed_seconds": elapsed,
        "load_ms": float(load[1]),
        "renderer_init_ms": float(init[1]),
        "offline_hits": int(stats[1]),
        "online_compiles": int(stats[2]),
        "online_compile_ms": float(stats[3]),
        "capture_sha256": hashlib.sha256(ppm).hexdigest(),
        "capture_size": len(ppm),
        "clear_sky": clear_sky,
        "requested_offline": mode,
    }


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("exe", type=Path)
    ap.add_argument("output", type=Path, help="Fresh, non-existent proof directory")
    ap.add_argument("--gpu", default="nvidia")
    ap.add_argument("--budget", type=float, default=55.0,
                    help="Startup-to-capture limit for default/accelerated mode")
    ap.add_argument("--online-control", action="store_true",
                    help="Also run explicit slow compiler control; not a retry")
    args = ap.parse_args()
    exe = args.exe.resolve(strict=True)
    if args.budget <= 0:
        ap.error("budget must be positive")
    result_dir = args.output.resolve()
    result_dir.mkdir(parents=True)
    results = {}
    cases = [
        ("default-cumulus", None, False, args.budget),
        ("explicit-fast-cumulus", "1", False, args.budget),
        ("default-clear", None, True, args.budget),
    ]
    if args.online_control:
        # This control deliberately retains the original slow compiler path.
        # It never counts as a successful accelerated startup.
        cases.append(("explicit-online-cumulus", "0", False, 240.0))
    for name, mode, clear, budget in cases:
        results[name] = capture(exe, result_dir / name, mode, clear, budget, args.gpu)
        print(name, json.dumps(results[name], sort_keys=True), flush=True)
    a = results["default-cumulus"]["capture_sha256"]
    if a != results["explicit-fast-cumulus"]["capture_sha256"]:
        raise RuntimeError("Default and explicit offline output differs")
    if a == results["default-clear"]["capture_sha256"]:
        raise RuntimeError("Clear-sky control did not change capture")
    if args.online_control and a != results["explicit-online-cumulus"]["capture_sha256"]:
        raise RuntimeError("Offline and online shader output differs")
    (result_dir / "results.json").write_text(json.dumps(results, indent=2) + "\n",
                                             encoding="utf-8")
    print("PASS: default D3D12 startup, exact shader replay, clear-sky control")


if __name__ == "__main__":
    main()
