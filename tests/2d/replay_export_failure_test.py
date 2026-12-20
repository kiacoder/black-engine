"""Linux integration check: a buffered PPM write can fail at close."""
import hashlib
import pathlib
import resource
import signal
import subprocess
import sys
import tempfile


def cap_output():
    signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
    resource.setrlimit(resource.RLIMIT_FSIZE, (46080, 46080))


def main():
    executable = str(pathlib.Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory() as work:
        frame = pathlib.Path(work) / "frame.ppm"
        normal = subprocess.run([executable, "-", str(frame)], capture_output=True, text=True)
        assert normal.returncode == 0 and normal.stdout == "Ticks=104 won=1\n", normal
        assert frame.stat().st_size == 46094
        assert hashlib.sha256(frame.read_bytes()).hexdigest() == (
            "f000e944051c3111c691c9ed6c17212f430f4569d5613b24ca6a49488a91048f"
        )
        missing = pathlib.Path(work) / "absent" / "frame.ppm"
        unavailable = subprocess.run([executable, "-", str(missing)], capture_output=True, text=True)
        assert unavailable.returncode == 1 and not unavailable.stdout, unavailable
        limited = subprocess.run(
            [executable, "-", str(frame)], capture_output=True, text=True, preexec_fn=cap_output
        )
        print(f"limited exit={limited.returncode} bytes={frame.stat().st_size}")
        assert limited.returncode == 1, (limited.stdout, limited.stderr)
        assert not limited.stdout and "PPM export" in limited.stderr, limited
        assert frame.stat().st_size == 46080


if __name__ == "__main__":
    main()
