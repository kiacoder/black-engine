"""Exercise the actual isolated supervisor and SDK CLI, not a mock worker."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def need(ok, message):
    if not ok:
        raise RuntimeError(message)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--require-strict", action="store_true", help="fail if strict kernel capability is unavailable")
    args = parser.parse_args()
    tool = Path(__file__).resolve().parents[1] / "tools/alembic_import_isolated.py"
    cli = args.cli.resolve(strict=True)
    data = args.source.read_bytes()
    with tempfile.TemporaryDirectory(prefix="black-abc-isolated-test-") as tmp:
        root = Path(tmp)
        src = root / "valid.abc"
        src.write_bytes(data)
        out = root / "valid.bgcache"

        def run(source, target):
            return subprocess.run([sys.executable, str(tool), "--cli", str(cli),
                                   str(source), str(target)], capture_output=True,
                                  text=True, timeout=90, check=False)

        positive = run(src, out)
        if sys.platform != "linux":
            need(not args.require_strict, "strict Linux worker required")
            need(positive.returncode == 1 and not out.exists()
                 and "unavailable on this OS" in positive.stderr,
                 f"unsupported OS must fail closed: {positive.stderr}")
            print("STRICT_ALEMBIC_UNAVAILABLE_REFUSAL PASS")
            return
        sys.path.insert(0, str(tool.parent))
        from import_worker_isolation import strict_isolation_available
        available, reason = strict_isolation_available()
        if not available:
            need(not args.require_strict, "strict worker required: " + reason)
            need(positive.returncode == 1 and not out.exists() and reason in positive.stderr,
                 f"unsupported Linux strict worker must fail closed: {positive.stderr}")
            print(f"STRICT_ALEMBIC_UNAVAILABLE_REFUSAL PASS (positive qualification skipped): {reason}")
            return
        need(positive.returncode == 0 and out.is_file(),
             f"strict actual SDK cook failed: {positive.stderr}")
        sha = hashlib.sha256(out.read_bytes()).hexdigest()
        need(sha == "8922bbb6694cbe8b7f9939121976f21e0828c22f1323aa181076367e5dc1d801",
             f"isolated cache changed {sha}")
        need(run(src, out).returncode == 1 and hashlib.sha256(out.read_bytes()).hexdigest() == sha,
             "existing destination overwritten")
        bad = root / "bad.abc"
        bad.write_bytes(data[:32])
        missing = root / "refused.bgcache"
        failed = run(bad, missing)
        need(failed.returncode == 1 and not missing.exists(),
             f"truncated native input was published: {failed.stderr}")
        # Every malformed corpus case also passes through the actual supervisor.
        cases = {f"truncate-{n}": data[:n] for n in
                 (0, 1, 4, 5, 15, 16, 32, len(data)//4, len(data)//2, len(data)-1)}
        cases["wrong-magic"] = b"X" + data[1:]
        for n in (16, len(data)//3, len(data)//2, len(data)-2):
            changed = bytearray(data)
            changed[n] ^= 1
            cases[f"single-bit-{n}"] = bytes(changed)
        accepted = 0
        for label, blob in cases.items():
            inp, target = root / f"{label}.abc", root / f"{label}.bgcache"
            inp.write_bytes(blob)
            case = run(inp, target)
            need(case.returncode in (0, 1), f"{label} abnormal supervisor exit")
            if case.returncode == 0:
                accepted += 1
                inp.unlink()
                verified = subprocess.run([str(cli), "stream-play", str(target)],
                                          timeout=20, capture_output=True)
                need(verified.returncode == 0, f"{label} published invalid cache")
            else:
                need(not target.exists(), f"{label} published partial output")
        need(accepted < len(cases), "all malformed corpus cases accepted")
        link = root / "linked.abc"
        link.symlink_to(src)
        need(run(link, missing).returncode == 1 and not missing.exists(),
             "symlink input unexpectedly accepted")
        fifo = root / "fifo.abc"
        os.mkfifo(fifo)
        need(run(fifo, missing).returncode == 1 and not missing.exists(),
             "nonregular FIFO input unexpectedly accepted")
        target_link = root / "link.bgcache"
        target_link.symlink_to(out)
        need(run(src, target_link).returncode == 1 and hashlib.sha256(out.read_bytes()).hexdigest() == sha,
             "symlink destination modified existing cache")
        src.unlink()
        played = subprocess.run([str(cli), "stream-play", str(out)], capture_output=True,
                                timeout=20)
        need(played.returncode == 0, "source-independent replay of isolated package failed")
        need(not tuple(root.glob(".black-abc-isolate-*")), "private stage leaked")
        print(f"STRICT_ALEMBIC_ISOLATED_INTEGRATION PASS cases={len(cases)} refused={len(cases)-accepted} accepted_valid_cache={accepted} sha256={sha}")


if __name__ == "__main__":
    main()