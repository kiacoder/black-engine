"""Bounded deterministic regression of actual native Ogawa CLI.

Not a fuzzer or proof of parser security: accepted mutations must still produce
a valid source-free cache. Any crash, timeout, unexpected exit, partial write or
overwrite fails the qualification run.
"""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile


def run(cli, *args):
    return subprocess.run([str(cli), *map(str, args)], capture_output=True,
                          timeout=20, check=False)


def need(condition, message):
    if not condition:
        raise RuntimeError(message)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--source", type=Path, required=True)
    args = parser.parse_args()
    cli = args.cli.resolve(strict=True)
    data = args.source.read_bytes()
    need(data.startswith(b"Ogawa") and 64 < len(data) < 65536, "expected small genuine Ogawa fixture")
    accepted, refused = [], []
    with tempfile.TemporaryDirectory(prefix="black-abc-malformed-") as tmp:
        root = Path(tmp)
        source = root / "valid.abc"
        source.write_bytes(data)
        valid = root / "valid.bgcache"
        result = run(cli, "alembic-cook", source, valid)
        need(result.returncode == 0 and valid.is_file(), f"real SDK positive failed: {result.stderr!r}")
        original_sha = digest(valid)
        cases = {f"truncate-{n}": data[:n] for n in
                 (0, 1, 4, 5, 15, 16, 32, len(data)//4, len(data)//2, len(data)-1)}
        cases["wrong-magic"] = b"X" + data[1:]
        # Mutations are fixed small byte flips, with no crafted offset arithmetic.
        for n in (16, len(data)//3, len(data)//2, len(data)-2):
            changed = bytearray(data)
            changed[n] ^= 1
            cases[f"single-bit-{n}"] = bytes(changed)
        for label, blob in cases.items():
            inp, out = root / f"{label}.abc", root / f"{label}.bgcache"
            inp.write_bytes(blob)
            result = run(cli, "alembic-cook", inp, out)
            need(result.returncode in (0, 1), f"{label} abnormal exit {result.returncode}: {result.stderr!r}")
            if result.returncode == 0:
                need(out.is_file(), f"{label} accepted without output")
                inp.unlink()
                played = run(cli, "stream-play", out)
                need(played.returncode == 0, f"{label} produced invalid package: {played.stderr!r}")
                accepted.append(label)
            else:
                need(not out.exists(), f"{label} refused with partial output")
                refused.append(label)
            inp.write_bytes(blob)
            overwrite = run(cli, "alembic-cook", inp, valid)
            need(overwrite.returncode == 1 and digest(valid) == original_sha,
                 f"{label} modified previously valid destination")
        source.unlink()
        need(run(cli, "stream-play", valid).returncode == 0, "valid source-free replay failed")
        need("wrong-magic" in refused and "truncate-15" in refused, "invalid header accepted")
        print(f"NATIVE_ALEMBIC_MALFORMED_REGRESSION PASS cases={len(cases)} refused={len(refused)} "
              f"accepted_valid_cache={len(accepted)} sha256={original_sha}")
        print("refused:", ", ".join(refused))
        print("accepted valid cache:", ", ".join(accepted))


if __name__ == "__main__":
    main()