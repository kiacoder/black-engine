"""Replay the exact Black Engine main-push WebGPU artifacts on local hardware.

No runner registration, external GPU service, unsafe Chrome flags, fallback API,
or persistent source checkout is used. Hosted graphics availability is recorded
separately. A missing local adapter or failed render is a failure, never a pass.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from webgpu_artifact_manifest import FILES, SDKS, manifest

REPO = "kiacoder/black-engine"
TOOLS = Path(__file__).resolve().parent


def gh_json(*args: str) -> dict:
    return json.loads(subprocess.check_output(["gh", *args], text=True, encoding="utf-8"))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run-id", type=int, required=True)
    parser.add_argument("--commit", required=True)
    parser.add_argument("--attempt", type=int, default=1)
    parser.add_argument("--sdk", choices=SDKS, action="append")
    args = parser.parse_args()
    if args.run_id <= 0 or args.attempt <= 0 or re.fullmatch(r"[a-f0-9]{40}", args.commit) is None:
        raise ValueError("Require exact positive run/attempt and full commit SHA")
    run = gh_json("run", "view", str(args.run_id), "--repo", REPO,
                  "--json", "headSha,headBranch,event,workflowName")
    if run != {"headSha": args.commit, "headBranch": "main", "event": "push",
               "workflowName": "Browser WASM builds"}:
        raise ValueError("Run is not the expected Black Engine main browser build")
    result = gh_json("api", f"repos/{REPO}/actions/runs/{args.run_id}/artifacts")
    stages = args.sdk or SDKS
    for sdk in stages:
        name = f"webgpu-linux-{sdk}-attempt-{args.attempt}"
        matches = [a for a in result["artifacts"] if a["name"] == name and not a["expired"]]
        if len(matches) != 1 or not 0 < matches[0]["size_in_bytes"] <= 64 * 1024 * 1024:
            raise ValueError(f"Expected one bounded published artifact: {name}")
        # gh is restricted to this owner's exact verified run and named artifact.
        with tempfile.TemporaryDirectory(prefix="black-webgpu-ci-") as folder:
            out = Path(folder)
            subprocess.run(["gh", "run", "download", str(args.run_id), "--repo", REPO,
                            "--name", name, "--dir", folder], check=True)
            if set(p.name for p in out.iterdir()) != {*FILES, "qualification.json"}:
                raise ValueError("Unexpected qualification artifact file inventory")
            metadata = out / "qualification.json"
            if metadata.is_symlink() or not metadata.is_file() or not 0 < metadata.stat().st_size <= 8192:
                raise ValueError("Invalid qualification manifest file")
            recorded = json.loads(metadata.read_text(encoding="utf-8"))
            if recorded != manifest(out, sdk, args.commit):
                raise ValueError("Artifact manifest hashes or commit do not match")
            print(f"Verified exact CI artifact {matches[0]['id']} SHA {args.commit} SDK {sdk}", flush=True)
            subprocess.run([sys.executable, str(TOOLS / "run_browser_smoke.py"),
                            "webgpu", "--out", folder], check=True)
            print(f"QUALIFIED actual local WebGPU runtime, CI artifact {matches[0]['id']}, SDK {sdk}", flush=True)
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (ValueError, KeyError, OSError, subprocess.CalledProcessError) as error:
        raise SystemExit(f"WebGPU hardware qualification failed: {error}")
