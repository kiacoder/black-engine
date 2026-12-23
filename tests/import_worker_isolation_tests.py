#!/usr/bin/env python3
"""Harmless synthetic canaries for strict worker isolation. No network traffic."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import Mock

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from import_worker_isolation import (StrictIsolationUnavailable, StrictWorkerFailure,
    StrictWorkerLimits, run_strict_worker, strict_isolation_available,
    _SECCOMP_REQUIRED_NAMES, _require_seccomp_syscalls)

CANARY = r"""
from pathlib import Path
import ctypes
import os
import resource
import socket
import sys
import threading
root=Path(sys.argv[1]); outside=Path(sys.argv[2])
def denied(action):
    try:action()
    except PermissionError:return
    raise AssertionError("Operation unexpectedly permitted")
assert (root/"in"/"source.txt").read_text()=="allowed"
(root/"out"/"candidate.txt").write_text("staged output")
denied(lambda:outside.read_text())
denied(lambda:outside.write_text("must not change"))
denied(lambda:(root/"in"/"source.txt").write_text("must not change"))
denied(lambda:os.chmod(outside,0o777))
for family,kind in [(socket.AF_INET,socket.SOCK_STREAM),(socket.AF_INET,socket.SOCK_DGRAM),
                    (socket.AF_INET6,socket.SOCK_STREAM),(socket.AF_UNIX,socket.SOCK_STREAM)]:
    denied(lambda:socket.socket(family,kind))
denied(lambda:socket.socketpair())
try:pid=os.fork()
except PermissionError:pass
else:
    if pid==0:os._exit(73)
    os.waitpid(pid,0)
    raise AssertionError("fork permitted")
denied(lambda:os.setsid())
completed=[]
t=threading.Thread(target=lambda:completed.append(1));t.start();t.join()
assert completed==[1]
assert ctypes.CDLL(None).prctl(39,0,0,0,0)==1
assert resource.getrlimit(resource.RLIMIT_AS)[1] <= 512*1024**2
assert resource.getrlimit(resource.RLIMIT_FSIZE)[1] <= 1024**2
assert resource.getrlimit(resource.RLIMIT_CORE)==(0,0)
assert Path("/proc/self/maps").read_text()  # own PID only, no broad /proc rule
assert os.environ["HOME"]==str(root/"out")
assert os.environ["TMPDIR"]==str(root/"out")
print("STRICT_WORKER_CANARY_PASS read_only_input, dedicated_output, outside_denied, metadata_denied, sockets_denied, fork_denied, thread_works, no_new_privs, limits")
"""
class WorkerTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(prefix="black-isolation-test-")
        self.addCleanup(self.temp.cleanup)
        self.base=Path(self.temp.name).resolve()
        self.private=self.base/"private";self.private.mkdir(mode=0o700)
        self.input=self.private/"in";self.input.mkdir()
        self.output=self.private/"out";self.output.mkdir()
        self.outside=self.base/"outside.txt";self.outside.write_text("safe canary")
        (self.input/"source.txt").write_text("allowed")
        self.exe=Path(sys.executable).resolve()
    def worker(self,text,limits=None,**changes):
        config=dict(private_root=self.private,cwd=self.output,read_paths=[self.input],
                    write_paths=[self.output],runtime_execute_paths=[self.exe],
                    runtime_read_paths=[],limits=limits or StrictWorkerLimits())
        config.update(changes)
        return run_strict_worker([self.exe,"-I","-c",text,str(self.private),str(self.outside)],**config)
    def require_supported(self):
        avail,why=strict_isolation_available()
        if not avail:
            if os.environ.get("BLACK_TEST_REQUIRE_STRICT")=="1":
                self.fail(why)
            self.skipTest(why)
    def test_explicit_unsupported(self):
        avail,why=strict_isolation_available()
        if avail:self.assertIn("Landlock ABI",why)
        else:
            with self.assertRaises(StrictIsolationUnavailable):self.worker("from pathlib import Path; Path('candidate.txt').write_text('must not launch')")
            self.assertFalse((self.output/"candidate.txt").exists())
    def test_required_syscall_table(self):
        lib=Mock()
        lib.seccomp_syscall_resolve_name.return_value=1
        _require_seccomp_syscalls(lib)
        self.assertEqual([x.args[0].decode("ascii") for x in
                          lib.seccomp_syscall_resolve_name.call_args_list],
                         list(_SECCOMP_REQUIRED_NAMES))
        for required in ("setxattrat","removexattrat","clone3","clone","prlimit64"):
            self.assertIn(required,_SECCOMP_REQUIRED_NAMES)
            lib.seccomp_syscall_resolve_name.side_effect=lambda n: -1 if n==required.encode("ascii") else 1
            with self.assertRaisesRegex(StrictIsolationUnavailable,"Strict.*"+required):
                _require_seccomp_syscalls(lib)

    def test_synthetic_canary(self):
        self.require_supported()
        prior_mode=self.outside.stat().st_mode
        limits=StrictWorkerLimits(address_space_bytes=512*1024**2,file_bytes=1024**2,log_bytes=65536)
        p=self.worker(CANARY,limits)
        self.assertEqual(p.returncode,0,p.stderr)
        self.assertIn("STRICT_WORKER_CANARY_PASS",p.stdout)
        self.assertEqual(self.outside.read_text(),"safe canary")
        self.assertEqual(self.outside.stat().st_mode,prior_mode)
        self.assertEqual((self.input/"source.txt").read_text(),"allowed")
        self.assertEqual((self.output/"candidate.txt").read_text(),"staged output")
    def test_timeout_and_log_limit(self):
        self.require_supported()
        code="from pathlib import Path; import time; Path('started').write_text('yes'); time.sleep(3); Path('late').write_text('bad')"
        with self.assertRaises(subprocess.TimeoutExpired):
            self.worker(code,StrictWorkerLimits(timeout_seconds=0.8))
        self.assertTrue((self.output/"started").exists())
        self.assertFalse((self.output/"late").exists())
        with self.assertRaises(StrictWorkerFailure):
            self.worker("print('x'*20000)",StrictWorkerLimits(log_bytes=1000))
        self.assertEqual(self.outside.read_text(),"safe canary")
    def test_bad_path_policy(self):
        self.require_supported()
        with self.assertRaises(ValueError):self.worker("pass",write_paths=[self.input])
        with self.assertRaises(ValueError):self.worker("pass",read_paths=[self.outside])
        (self.output/"alias").symlink_to(self.outside)
        with self.assertRaises(ValueError):self.worker("pass")
        (self.output/"alias").unlink()
        os.link(self.outside,self.output/"hardlink")
        with self.assertRaises(ValueError):self.worker("pass")
        self.assertEqual(self.outside.read_text(),"safe canary")
    def test_staged_output_budget(self):
        self.require_supported()
        code="from pathlib import Path; [Path(str(i)).write_bytes(b'x'*6000) for i in range(3)]"
        with self.assertRaises(StrictWorkerFailure):
            self.worker(code,StrictWorkerLimits(file_bytes=8192,output_bytes=10000))
        self.assertEqual(self.outside.read_text(),"safe canary")

    def test_closed_logs_do_not_disable_output_monitor(self):
        self.require_supported()
        # Harmless bounded synthetic output. Closing both pipes must not
        # disable monitoring while the worker is still alive.
        code=("import os, time; from pathlib import Path; os.close(1); os.close(2); "
              "Path('a').write_bytes(b'x'*6000); Path('b').write_bytes(b'x'*6000); "
              "time.sleep(2); Path('late').write_text('unexpected')")
        with self.assertRaises(StrictWorkerFailure):
            self.worker(code,StrictWorkerLimits(timeout_seconds=6,file_bytes=8192,output_bytes=10000))
        self.assertFalse((self.output/"late").exists())
        self.assertEqual(self.outside.read_text(),"safe canary")

    def test_closed_logs_valid_worker(self):
        self.require_supported()
        code=("import os, time; from pathlib import Path; os.close(1); os.close(2); "
              "time.sleep(0.15); Path('valid').write_text('ok')")
        proc=self.worker(code,StrictWorkerLimits(timeout_seconds=6))
        self.assertEqual(proc.returncode,0)
        self.assertEqual((self.output/"valid").read_text(),"ok")

    def test_file_size_limit(self):
        self.require_supported()
        p=self.worker("from pathlib import Path; Path('large').write_bytes(b'x'*131072)",StrictWorkerLimits(file_bytes=8192))
        self.assertNotEqual(p.returncode,0)
        self.assertLessEqual((self.output/"large").stat().st_size,8192)
        self.assertEqual(self.outside.read_text(),"safe canary")

if __name__=="__main__":
    unittest.main(verbosity=2)
