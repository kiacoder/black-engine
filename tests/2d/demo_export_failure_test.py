"""Verify the textured demo propagates a buffered output failure on Linux."""
import hashlib
import pathlib
import resource
import signal
import subprocess
import sys
import tempfile


def cap_output():
    signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
    resource.setrlimit(resource.RLIMIT_FSIZE, (172800, 172800))


def main():
    executable = str(pathlib.Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory() as work:
        frame = pathlib.Path(work) / "demo.ppm"
        normal = subprocess.run([executable, str(frame)], capture_output=True, text=True)
        assert normal.returncode == 0 and frame.stat().st_size == 172815, normal
        assert hashlib.sha256(frame.read_bytes()).hexdigest() == (
            "c22af1bb7098fa3cbcbf6dd9ff6ff2f55c67978a0641de6bed619cbe1e4adfd9"
        )
        limited = subprocess.run(
            [executable, str(frame)], capture_output=True, text=True, preexec_fn=cap_output
        )
        print(f"limited exit={limited.returncode} bytes={frame.stat().st_size}", flush=True)
        assert limited.returncode == 1, (limited.stdout, limited.stderr)
        assert not limited.stdout and "PPM export" in limited.stderr, limited
        assert frame.stat().st_size == 172800


if __name__ == "__main__":
    main()
