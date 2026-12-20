"""Portable CLI export regressions; use disposable files only."""
import hashlib
import os
import pathlib
import subprocess
import sys
import tempfile


def run(exe, *args):
    return subprocess.run([exe, *map(str, args)], capture_output=True, text=True, timeout=15)


def main():
    demo, replay = (str(pathlib.Path(p).resolve()) for p in sys.argv[1:3])
    trace = b"BE2D-1\n40 2\n24 8\n40 2\n"
    with tempfile.TemporaryDirectory() as work:
        root = pathlib.Path(work)
        source = root / "win.trace"
        source.write_bytes(trace)
        cases = [
            (demo, [], 172815, "c22af1bb7098fa3cbcbf6dd9ff6ff2f55c67978a0641de6bed619cbe1e4adfd9"),
            (replay, [source], 46094, "f000e944051c3111c691c9ed6c17212f430f4569d5613b24ca6a49488a91048f"),
        ]
        for index, (exe, args, size, digest) in enumerate(cases):
            frame = root / f"frame{index}.ppm"
            result = run(exe, *args, frame)
            assert result.returncode == 0, result
            data = frame.read_bytes()
            assert len(data) == size and hashlib.sha256(data).hexdigest() == digest
            for bad in (root / "missing" / "out.ppm", root):
                result = run(exe, *args, bad)
                assert result.returncode == 1 and not result.stdout, result
            print(f"CLI {index}: golden hash and invalid output paths PASS")
        aliases = [source]
        hard = root / "hardlink.ppm"
        os.link(source, hard)
        aliases.append(hard)
        symbolic = root / "symlink.ppm"
        try:
            symbolic.symlink_to(source)
        except OSError as exc:
            if os.name != "nt" or getattr(exc, "winerror", None) not in (5, 1314):
                raise
            print(f"SKIP symlink: Windows privilege unavailable ({exc.winerror})")
        else:
            aliases.append(symbolic)
        for alias in aliases:
            result = run(replay, source, alias)
            assert result.returncode == 1 and not result.stdout and "same file" in result.stderr, result
            assert source.read_bytes() == alias.read_bytes() == trace
            print(f"Alias {alias.name}: PASS")
    print("Portable export regression PASS")


if __name__ == "__main__":
    main()
