"""Record the exact public WebGPU preview files from a verified CI build."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re

FILES = ("index.html", "browser_input.js", "black_engine_webgpu.js", "black_engine_webgpu.wasm")
SDKS = ("4.0.9", "7.0.0")


def manifest(out: Path, sdk: str, commit: str) -> dict:
    if sdk not in SDKS or re.fullmatch(r"[a-f0-9]{40}", commit) is None:
        raise ValueError("Expected a pinned SDK and full commit SHA")
    result = {"sdk": sdk, "commit": commit, "files": {}}
    for name in FILES:
        path = out / name
        if not path.is_file() or path.is_symlink() or not 0 < path.stat().st_size <= 64 * 1024 * 1024:
            raise ValueError(f"Missing, linked or unexpected artifact size: {name}")
        result["files"][name] = {
            "bytes": path.stat().st_size,
            "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
        }
    return result


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--sdk", choices=SDKS, required=True)
    parser.add_argument("--commit", required=True)
    args = parser.parse_args()
    (args.out / "qualification.json").write_text(
        json.dumps(manifest(args.out, args.sdk, args.commit), indent=2) + "\n", encoding="utf-8"
    )


if __name__ == "__main__":
    main()
