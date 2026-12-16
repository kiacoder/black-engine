"""Replay CLI must not overwrite its input or an alias of it."""
import os
import pathlib
import subprocess
import sys
import tempfile


def main():
    executable = str(pathlib.Path(sys.argv[1]).resolve())
    trace = b"BE2D-1\n40 2\n24 8\n40 2\n"
    failures = []
    with tempfile.TemporaryDirectory() as work:
        root = pathlib.Path(work)
        for alias in ("same", "hardlink", "symlink"):
            source = root / f"{alias}.trace"
            source.write_bytes(trace)
            output = source
            if alias == "hardlink":
                output = root / "linked-output.ppm"
                os.link(source, output)
            elif alias == "symlink":
                output = root / "symlink-output.ppm"
                output.symlink_to(source)
            result = subprocess.run(
                [executable, str(source), str(output)], capture_output=True, text=True
            )
            unchanged = source.read_bytes() == trace
            print(f"{alias}: exit={result.returncode} source_unchanged={unchanged}", flush=True)
            if (result.returncode != 1 or result.stdout or
                    "same file" not in result.stderr or not unchanged or
                    output.read_bytes() != trace):
                failures.append(alias)
    if failures:
        raise SystemExit("Alias protection failed: " + ", ".join(failures))


if __name__ == "__main__":
    main()
