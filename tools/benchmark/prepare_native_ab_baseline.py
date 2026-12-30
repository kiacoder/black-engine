"""Prepare the comparison baseline without double-installing diagnostics."""
import argparse
from pathlib import Path
import re
import subprocess

ENGINE_FILES = ("engine/renderer.h", "engine/renderer.cpp")
MARKERS = (
    (0, r"\bgeometryRebuildCount\s*=\s*0\b"),
    (1, r"\bgeometryRebuildCount_\s*=\s*0\b"),
    (1, r"\+\+\s*geometryRebuildCount_\s*;"),
    (1, r"\bframeDiagnostics_\.geometryRebuildCount\s*=\s*geometryRebuildCount_\s*;"),
)


def diagnostics_state(root: Path) -> str:
    """Distinguish an already complete contract from a genuinely old baseline."""
    sources = [(root / f).read_text(encoding="utf-8-sig") for f in ENGINE_FILES]
    counts = [len(re.findall(pattern, sources[index])) for index, pattern in MARKERS]
    if counts == [1, 1, 1, 1]:
        return "present"
    if counts == [0, 0, 0, 0] and not any(
            re.search(r"\bgeometryRebuildCount_?\b", source) for source in sources):
        return "absent"
    raise RuntimeError(f"Partial or duplicate geometry diagnostics contract: {counts}")


def git(root, *args):
    subprocess.run(["git", "-C", str(root), *args], check=True)


def prepare(root: Path, patch: Path) -> str:
    root = root.resolve()
    patch = patch.resolve()
    # Do not overlay changes on a modified baseline. The separate harness
    # copy is allowed; the engine itself must match the selected revision.
    git(root, "diff", "--exit-code", "HEAD", "--", "engine")
    state = diagnostics_state(root)
    if state == "present":
        print("Baseline diagnostics already present; no renderer patch applied.")
        return "already-present"
    git(root, "apply", "--check", "--ignore-whitespace", "--verbose", str(patch))
    git(root, "apply", "--ignore-whitespace", "--verbose", str(patch))
    if diagnostics_state(root) != "present":
        raise RuntimeError("Applied patch did not establish the full diagnostics contract")
    print("Legacy baseline received the diagnostics-only patch.")
    return "patched"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", type=Path, required=True)
    parser.add_argument("--patch", type=Path, required=True)
    args = parser.parse_args()
    prepare(args.baseline, args.patch)


if __name__ == "__main__":
    main()
