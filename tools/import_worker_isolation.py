#!/usr/bin/env python3
"""Explicit Linux import-worker filesystem/process isolation, fail closed.

This is an opt-in bounded local worker profile, not a VM, untrusted-kernel
sandbox, container, or Windows security claim. Only staged regular input and
dedicated output directories and explicitly supplied read-only runtimes are
permitted. Linux x86_64, nonroot, Landlock ABI >= 6 and libseccomp are required.
No socket descriptors are inherited or created; only threads (not child
processes) may be created. System runtime paths are enumerated, never root,
user home, /proc, /sys, or a broad device directory. See Linux Landlock UAPI:
https://docs.kernel.org/userspace-api/landlock.html
"""
from __future__ import annotations

import ctypes
from dataclasses import asdict, dataclass
import errno
import json
import math
import os
from pathlib import Path
import platform
import selectors
import signal
import stat
import subprocess
import sys
import time
from typing import Mapping, Sequence

class StrictIsolationUnavailable(RuntimeError):
    """The requested isolation could not be established; worker not run."""

class StrictWorkerFailure(RuntimeError):
    """Strict worker exceeded a bounded orchestration policy."""

@dataclass(frozen=True)
class StrictWorkerLimits:
    timeout_seconds: float = 120.0
    address_space_bytes: int = 2 * 1024**3
    cpu_seconds: int = 120
    file_bytes: int = 256 * 1024**2
    log_bytes: int = 1024**2
    process_limit: int = 256
    open_files: int = 128
    output_bytes: int = 512 * 1024**2
    output_entries: int = 4096

# Linux x86_64 UAPI ABI numbers verified via actual kernel. The module refuses
# other architectures rather than guessing syscall numbering or semantics.
_CREATE_RULESET, _ADD_RULE, _RESTRICT_SELF = 444, 445, 446
_CREATE_RULESET_VERSION = 1
_RULE_PATH_BENEATH = 1
_EXECUTE = 1 << 0
_WRITE_FILE = 1 << 1
_READ_FILE = 1 << 2
_READ_DIR = 1 << 3
_REMOVE_DIR = 1 << 4
_REMOVE_FILE = 1 << 5
_MAKE_DIR = 1 << 7
_MAKE_REG = 1 << 8
_TRUNCATE = 1 << 14
_HANDLED_FS = (1 << 16) - 1  # ABI5 includes device ioctl; denies unknown device use
_HANDLED_NET = 3  # TCP bind and connect; no allow rules
_SCOPED = 3  # abstract UNIX sockets and signals outside the domain (ABI6)
_READ_DIR_MASK = _READ_FILE | _READ_DIR
_WRITE_DIR_MASK = _READ_DIR_MASK | _WRITE_FILE | _REMOVE_DIR | _REMOVE_FILE | _MAKE_DIR | _MAKE_REG | _TRUNCATE

# Shared by the capability check and enforcing filter; older name tables
# must fail closed rather than omit a denial.
_SECCOMP_DENIED_NAMES = (
    "socket socketpair connect bind listen accept accept4 sendto sendmsg sendmmsg recvfrom recvmsg recvmmsg "
    "getsockname getpeername getsockopt setsockopt "
    "fork vfork unshare setns setsid setpgid ptrace process_vm_readv process_vm_writev "
    "pidfd_getfd pidfd_open pidfd_send_signal io_uring_setup io_uring_enter io_uring_register "
    "bpf perf_event_open userfaultfd open_by_handle_at name_to_handle_at process_madvise "
    "chmod fchmod fchmodat fchmodat2 chown fchown lchown fchownat utime utimes futimesat utimensat "
    "setxattr lsetxattr fsetxattr removexattr lremovexattr fremovexattr setxattrat removexattrat "
    "keyctl add_key request_key shmget shmat shmctl semget semop semctl msgget msgsnd msgrcv msgctl "
    "mq_open mq_unlink memfd_create execveat setpriority"
).split()
_SECCOMP_REQUIRED_NAMES = (*_SECCOMP_DENIED_NAMES, "clone3", "clone", "prlimit64")

def _require_seccomp_syscalls(lib):
    lib.seccomp_syscall_resolve_name.argtypes = [ctypes.c_char_p]
    lib.seccomp_syscall_resolve_name.restype = ctypes.c_int
    for name in _SECCOMP_REQUIRED_NAMES:
        if lib.seccomp_syscall_resolve_name(name.encode("ascii")) < 0:
            raise StrictIsolationUnavailable(f"Strict import worker: Required seccomp syscall unavailable: {name}")

class _RulesetAttr(ctypes.Structure):
    _fields_ = [("handled_access_fs", ctypes.c_uint64),
                ("handled_access_net", ctypes.c_uint64),
                ("scoped", ctypes.c_uint64)]

class _PathRule(ctypes.Structure):
    _pack_ = 1
    _fields_ = [("allowed_access", ctypes.c_uint64), ("parent_fd", ctypes.c_int32)]

class _ArgCmp(ctypes.Structure):
    _fields_ = [("arg", ctypes.c_uint), ("op", ctypes.c_uint),
                ("datum_a", ctypes.c_uint64), ("datum_b", ctypes.c_uint64)]

def _libc():
    libc = ctypes.CDLL(None, use_errno=True)
    libc.syscall.restype = ctypes.c_long
    libc.prctl.restype = ctypes.c_int
    return libc

def _check_linux() -> int:
    if sys.platform != "linux" or platform.machine() != "x86_64" or os.getuid() == 0 or os.geteuid() != os.getuid():
        raise StrictIsolationUnavailable("Strict import worker requires nonroot Linux x86_64")
    if os.getresuid() != (os.getuid(),)*3 or os.getresgid() != (os.getgid(),)*3:
        raise StrictIsolationUnavailable("Strict worker refuses set-ID execution context")
    # Existing capabilities are not removed by no_new_privs. Refuse an
    # already-privileged caller/launcher rather than claiming containment.
    try:
        cap_lines={line.split(":",1)[0]:line.split(":",1)[1].strip()
                   for line in Path("/proc/self/status").read_text().splitlines() if line.startswith("Cap")}
        if any(int(cap_lines[key],16) for key in ("CapInh","CapPrm","CapEff","CapAmb")):
            raise StrictIsolationUnavailable("Strict worker refuses existing process capabilities")
    except (OSError,ValueError,KeyError) as exc:
        raise StrictIsolationUnavailable("Cannot verify unprivileged process capabilities") from exc
    libc = _libc()
    abi = int(libc.syscall(_CREATE_RULESET, None, 0, _CREATE_RULESET_VERSION))
    if abi < 6:
        raise StrictIsolationUnavailable(f"Strict import worker requires Landlock ABI >= 6 (observed {abi})")
    try:
        seccomp = ctypes.CDLL("libseccomp.so.2", use_errno=True)
    except OSError as exc:
        raise StrictIsolationUnavailable("Strict import worker requires libseccomp.so.2") from exc
    _require_seccomp_syscalls(seccomp)
    return abi

def strict_isolation_available() -> tuple[bool, str]:
    """Capability probe only; actual per-worker restriction must also succeed."""
    try:
        abi = _check_linux()
        return True, f"Linux x86_64 Landlock ABI {abi} and libseccomp available"
    except StrictIsolationUnavailable as exc:
        return False, str(exc)

def _check_limits(limits: StrictWorkerLimits) -> None:
    if (type(limits.timeout_seconds) not in (int, float) or not math.isfinite(limits.timeout_seconds)
        or not 0 < limits.timeout_seconds <= 600):
        raise ValueError("Invalid strict worker timeout")
    caps = {"address_space_bytes": (64*1024**2, 8*1024**3),
            "cpu_seconds": (1, 600), "file_bytes": (1, 1024**3),
            "log_bytes": (1, 8*1024**2), "process_limit": (8, 1024),
            "open_files": (16, 512), "output_bytes": (1, 2*1024**3),
            "output_entries": (1, 65536)}
    for field, (low, high) in caps.items():
        value = getattr(limits, field)
        if type(value) is not int or not low <= value <= high:
            raise ValueError(f"Invalid strict worker limit: {field}")

def _inside(path: Path, parent: Path) -> bool:
    return path == parent or path.is_relative_to(parent)

def _overlap(x: Path, y: Path) -> bool:
    return _inside(x, y) or _inside(y, x)

def _private_path(path, root: Path) -> Path:
    raw = Path(path).absolute()
    canonical = raw.resolve(strict=True)
    if raw != canonical or canonical == root or not _inside(canonical, root):
        raise ValueError("Strict staged paths must be real descendants of private_root")
    return canonical

def _audit_private(path: Path) -> None:
    """Copied trees only: no symlinks, special files, or host hardlinks."""
    todo = [path]
    entries = 0
    uid = os.getuid()
    while todo:
        current = todo.pop()
        st = current.lstat()
        entries += 1
        if entries > 65536 or st.st_uid != uid:
            raise ValueError("Strict staged tree ownership/entry budget")
        if stat.S_ISDIR(st.st_mode):
            # Bounded traversal: do not materialize an arbitrarily large listing.
            with os.scandir(current) as it:
                for ent in it:
                    if entries + len(todo) >= 65536:
                        raise ValueError("Strict staged tree entry budget")
                    todo.append(Path(ent.path))
        elif not stat.S_ISREG(st.st_mode) or st.st_nlink != 1:
            raise ValueError("Strict staged tree contains symlink, hardlink, or special file")

def _runtime_path(path) -> Path:
    canonical = Path(path).resolve(strict=True)
    home = Path.home().resolve()
    banned = [Path("/"), Path("/home"), Path("/mnt"), Path("/run"), Path("/tmp"), Path("/var"), Path("/usr"), Path("/etc"), Path("/proc"), Path("/sys"), Path("/dev"),home]
    if canonical in banned or any(_inside(canonical, p) for p in (Path("/proc"),Path("/sys"),Path("/dev"),Path("/run"))):
        raise ValueError(f"Overbroad or special strict runtime path: {canonical}")
    if not (canonical.is_file() or canonical.is_dir()):
        raise ValueError("Strict runtime path is not a regular file/directory")
    return canonical

def _prepare(argv, private_root, cwd, read_paths, write_paths, runtime_read_paths, runtime_execute_paths, env, limits):
    _check_limits(limits)
    if not argv or len(argv)>512 or sum(len(str(x)) for x in argv)>128*1024:
        raise ValueError("Invalid strict worker arguments")
    root_raw = Path(private_root).absolute()
    root = root_raw.resolve(strict=True)
    st = root.stat()
    if root_raw != root or not stat.S_ISDIR(st.st_mode) or st.st_uid != os.getuid() or st.st_mode & 0o077:
        raise ValueError("Strict private_root must be a real owner-only directory (0700)")
    reads = [_private_path(p,root) for p in read_paths]
    writes = [_private_path(p,root) for p in write_paths]
    work = _private_path(cwd,root)
    rr = [_runtime_path(p) for p in runtime_read_paths]
    rx = [_runtime_path(p) for p in runtime_execute_paths]
    if not reads or not writes or len(reads)+len(writes)+len(rr)+len(rx)>1024:
        raise ValueError("Strict worker requires bounded explicit read/write rules")
    if any(not p.is_dir() for p in writes) or not any(_inside(work,p) for p in writes) or not work.is_dir():
        raise ValueError("Strict worker cwd must be inside a dedicated writable directory")
    if any(_overlap(a,b) for a in writes for b in reads+rr+rx):
        raise ValueError("Strict writable paths overlap read-only inputs or runtime")
    for path in reads+writes:
        _audit_private(path)
    exe = _runtime_path(argv[0])
    if not Path(argv[0]).is_absolute() or exe not in rx or not exe.is_file() or not os.access(exe,os.X_OK):
        raise ValueError("Strict worker executable must be an explicit absolute executable file")
    for path in rx:
        if not path.is_file():
            raise ValueError("Only exact executable files may receive strict runtime execute permission")
        with path.open("rb") as f:
            if f.read(4)!=b"\x7fELF":
                raise ValueError("Strict worker execute path must be a Linux ELF executable")
    worker_env = {"PATH":"/usr/bin:/bin","LANG":"C.UTF-8","LC_ALL":"C.UTF-8",
                  "PYTHONNOUSERSITE":"1","PYTHONDONTWRITEBYTECODE":"1",
                  "OMP_NUM_THREADS":"4","OPENBLAS_NUM_THREADS":"4",
                  "MKL_NUM_THREADS":"4","NUMEXPR_NUM_THREADS":"4"}
    allowed = {"PATH","LANG","LC_ALL","LD_LIBRARY_PATH","PYTHONPATH","PYTHONNOUSERSITE",
               "PYTHONDONTWRITEBYTECODE","OMP_NUM_THREADS","OPENBLAS_NUM_THREADS",
               "MKL_NUM_THREADS","NUMEXPR_NUM_THREADS","QT_QPA_PLATFORM","PYTHONUTF8",
               "BLENDER_USER_CONFIG","BLENDER_USER_SCRIPTS","BLENDER_USER_DATAFILES","BLENDER_USER_EXTENSIONS",
               "HOME","TMPDIR","TEMP","TMP"}
    for key,value in (env or {}).items():
        if key not in allowed or not isinstance(value,str) or "\0" in value or len(value)>8192:
            raise ValueError("Unsupported strict worker environment entry")
        if key in {"HOME","TMPDIR","TEMP","TMP"}:
            continue  # force private staging
        if key.startswith("BLENDER_USER_"):
            env_path=Path(value).resolve(strict=True)
            if not any(_inside(env_path,p) for p in writes):
                raise ValueError("Blender user path must be isolated under writable staging")
        worker_env[key]=value
    for name in ("HOME","TMPDIR","TEMP","TMP","XDG_CACHE_HOME","XDG_CONFIG_HOME","XDG_DATA_HOME"):
        worker_env[name]=str(work)
    # Preserve an absolute venv interpreter alias in argv[0], while the resolved
    # ELF target above is the only execute permission. Python detects venv via alias.
    return dict(argv=[str(Path(argv[0]).absolute()),*(str(x) for x in argv[1:])],cwd=str(work),
                read_paths=[str(p) for p in reads],write_paths=[str(p) for p in writes],
                runtime_read_paths=[str(p) for p in rr],runtime_execute_paths=[str(p) for p in rx],
                env=worker_env,limits=asdict(limits))

def _system_rules() -> list[tuple[Path,int]]:
    # Public runtime libraries, locale/font tables, and loader configuration.
    # No entire /etc, /dev, /proc, /sys, /run, or user-home rule.
    dirs=("/usr/lib","/usr/lib64","/lib","/lib64","/usr/local/lib",
          "/usr/share/locale","/usr/share/zoneinfo","/usr/share/fonts",
          "/usr/share/mime","/etc/fonts")
    files=("/etc/ld.so.cache","/etc/localtime","/etc/nsswitch.conf")
    rules=[]
    for name in dirs:
        p=Path(name)
        if p.is_dir():rules.append((p.resolve(),_READ_DIR_MASK))
    for name in files:
        p=Path(name)
        if p.is_file():rules.append((p.resolve(),_READ_FILE))
    loader=Path("/lib64/ld-linux-x86-64.so.2")
    if not loader.is_file():
        raise StrictIsolationUnavailable("Expected Linux x86_64 dynamic loader not found")
    rules.append((loader.resolve(),_READ_FILE|_EXECUTE))
    # Certain bundled compute runtimes inspect only their own ELF mappings.
    # Resolve in this single-threaded launcher: exec preserves the PID.
    own_maps=Path("/proc/self/maps").resolve(strict=True)
    rules.append((own_maps,_READ_FILE))
    for name,mask in (("/dev/null",_READ_FILE|_WRITE_FILE|_TRUNCATE),("/dev/urandom",_READ_FILE)):
        p=Path(name)
        if p.exists():rules.append((p,mask))
    return rules

def _install_landlock(libc, cfg):
    attr=_RulesetAttr(_HANDLED_FS,_HANDLED_NET,_SCOPED)
    fd=libc.syscall(_CREATE_RULESET,ctypes.byref(attr),ctypes.sizeof(attr),0)
    if fd<0:raise OSError(ctypes.get_errno(),"landlock_create_ruleset")
    try:
        rules=_system_rules()
        for name in cfg["read_paths"]+cfg["runtime_read_paths"]:
            p=Path(name)
            rules.append((p,_READ_DIR_MASK if p.is_dir() else _READ_FILE))
        for name in cfg["runtime_execute_paths"]:
            rules.append((Path(name),_READ_FILE|_EXECUTE))
        for name in cfg["write_paths"]:
            rules.append((Path(name),_WRITE_DIR_MASK))
        merged={}
        for path,mask in rules:
            merged[path]=merged.get(path,0)|mask
        for path,mask in merged.items():
            parent=os.open(path,os.O_PATH|os.O_CLOEXEC|os.O_NOFOLLOW)
            try:
                rule=_PathRule(mask,parent)
                if libc.syscall(_ADD_RULE,fd,_RULE_PATH_BENEATH,ctypes.byref(rule),0)<0:
                    raise OSError(ctypes.get_errno(),f"landlock_add_rule: {path}")
            finally:
                os.close(parent)
        if libc.syscall(_RESTRICT_SELF,fd,0)<0:
            raise OSError(ctypes.get_errno(),"landlock_restrict_self")
    finally:
        os.close(fd)

def _install_seccomp(lib):
    # libseccomp checks native architecture. Do not silently omit unavailable
    # safeguards. No alternate architecture or x32 rules are added.
    lib.seccomp_init.argtypes=[ctypes.c_uint32];lib.seccomp_init.restype=ctypes.c_void_p
    lib.seccomp_release.argtypes=[ctypes.c_void_p]
    lib.seccomp_syscall_resolve_name.argtypes=[ctypes.c_char_p];lib.seccomp_syscall_resolve_name.restype=ctypes.c_int
    lib.seccomp_rule_add_array.argtypes=[ctypes.c_void_p,ctypes.c_uint32,ctypes.c_int,ctypes.c_uint,ctypes.POINTER(_ArgCmp)]
    lib.seccomp_rule_add_array.restype=ctypes.c_int
    lib.seccomp_load.argtypes=[ctypes.c_void_p];lib.seccomp_load.restype=ctypes.c_int
    allow=0x7fff0000;deny=0x00050000|errno.EPERM;notimpl=0x00050000|errno.ENOSYS
    ctx=lib.seccomp_init(allow)
    if not ctx:raise StrictIsolationUnavailable("seccomp_init failed")
    def add(name,action=deny,comparisons=()):
        num=lib.seccomp_syscall_resolve_name(name.encode("ascii"))
        if num<0:raise StrictIsolationUnavailable(f"Strict import worker: Required seccomp syscall unavailable: {name}")
        args=(_ArgCmp*len(comparisons))(*comparisons) if comparisons else None
        result=lib.seccomp_rule_add_array(ctx,action,num,len(comparisons),args)
        if result<0:raise OSError(-result,f"seccomp rule {name}")
    try:
        # Socket creation AND use are denied, all address families. No
        # inherited network descriptors (close_fds + explicit ready pipe).
        for name in _SECCOMP_DENIED_NAMES:add(name)
        # glibc normally retries pthread creation through classic clone on
        # ENOSYS. Only CLONE_THREAD is permitted; no fork/descendant escape.
        add("clone3",notimpl)
        add("clone",deny,(_ArgCmp(0,7,0x00010000,0),))   # MASKED_EQ, missing CLONE_THREAD
        for bit in (0x00020000,0x02000000,0x04000000,0x08000000,0x10000000,0x20000000,0x40000000):
            add("clone",deny,(_ArgCmp(0,7,bit,bit),))
        # getrlimit/setrlimit on self remain usable; cannot target other PIDs.
        add("prlimit64",deny,(_ArgCmp(0,1,0,0),)) # NE 0
        result=lib.seccomp_load(ctx)
        if result<0:raise OSError(-result,"seccomp_load")
    finally:
        lib.seccomp_release(ctx)

def _apply_limits(limits):
    import resource
    pairs=[(resource.RLIMIT_AS,limits["address_space_bytes"]),
           (resource.RLIMIT_CPU,limits["cpu_seconds"]),
           (resource.RLIMIT_FSIZE,limits["file_bytes"]),
           (resource.RLIMIT_NPROC,limits["process_limit"]),
           (resource.RLIMIT_NOFILE,limits["open_files"]),
           (resource.RLIMIT_CORE,0)]
    for kind,value in pairs:
        _,hard=resource.getrlimit(kind)
        chosen=value if hard==resource.RLIM_INFINITY else min(value,hard)
        resource.setrlimit(kind,(chosen,chosen))

def _launch(config_text: str, ready_fd: int) -> int:
    # Single-threaded trusted launcher; all restrictions are installed before
    # executing the first untrusted parser instruction in the target executable.
    try:
        _check_linux()
        cfg=json.loads(config_text)
        libc=_libc();seccomp=ctypes.CDLL("libseccomp.so.2",use_errno=True)
        os.chdir(cfg["cwd"]);os.umask(0o077)
        if libc.prctl(38,1,0,0,0)!=0:raise OSError(ctypes.get_errno(),"PR_SET_NO_NEW_PRIVS")
        _apply_limits(cfg["limits"])
        _install_landlock(libc,cfg)
        _install_seccomp(seccomp)
        os.write(ready_fd,b"STRICT_READY_V1")
        os.set_inheritable(ready_fd,False)
        os.execve(cfg["argv"][0],cfg["argv"],cfg["env"])
    except BaseException as exc:
        print(f"Strict import worker setup/exec refused: {exc}",file=sys.stderr,flush=True)
        return 125
    return 125

def _monitor_staging_outputs(paths, limits):
    # Poll the named staged tree plus a final scan. This is not a filesystem
    # quota: in-flight writes/unlinked FDs and OS cache are not included.
    roots=[Path(p) for p in paths]
    roots=list(dict.fromkeys(roots))
    todo=[p for p in roots if not any(p!=other and _inside(p,other) for other in roots)]
    entries=0;total=0
    while todo:
        path=todo.pop()
        try:st=path.lstat()
        except FileNotFoundError:continue # worker may atomically rename
        entries+=1
        if entries>limits.output_entries:
            raise StrictWorkerFailure("Strict import worker exceeded staged output entry budget")
        if stat.S_ISDIR(st.st_mode):
            try:
                with os.scandir(path) as iterator:
                    for ent in iterator:
                        if entries+len(todo)>=limits.output_entries:
                            raise StrictWorkerFailure("Strict import worker exceeded staged output entry budget")
                        todo.append(Path(ent.path))
            except FileNotFoundError:continue
        elif stat.S_ISREG(st.st_mode) and st.st_nlink==1:
            total+=st.st_size
            if total>limits.output_bytes:
                raise StrictWorkerFailure("Strict import worker exceeded staged output byte budget")
        else:raise StrictWorkerFailure("Strict import worker produced unexpected staged file type/link")

def _stop(proc):
    if proc.poll() is None:
        try:os.killpg(proc.pid,signal.SIGKILL)
        except ProcessLookupError:pass
    proc.wait()

def run_strict_worker(argv: Sequence[str|Path], *, private_root: Path, cwd: Path,
                      read_paths: Sequence[Path], write_paths: Sequence[Path],
                      runtime_read_paths: Sequence[Path]=(), runtime_execute_paths: Sequence[Path]=(),
                      env: Mapping[str,str]|None=None, limits: StrictWorkerLimits=StrictWorkerLimits()) -> subprocess.CompletedProcess[str]:
    """Run a bounded isolated worker; never silently fall back.

    The caller owns staging and final publication. Interrupted/failed worker
    output remains staging data only. Standard output+error combined are capped.
    The private root must be owner-only and exclusively controlled by caller;
    no concurrent mutation of staged files/runtime directories is supported.
    """
    _check_linux()
    cfg=_prepare(argv,private_root,cwd,read_paths,write_paths,runtime_read_paths,runtime_execute_paths,env,limits)
    encoded=json.dumps(cfg,separators=(",",":"),ensure_ascii=True)
    if len(encoded)>96*1024:raise ValueError("Strict worker launch config exceeds bounded argv size")
    rfd,wfd=os.pipe()
    proc=None;out=bytearray();err=bytearray()
    selector=selectors.DefaultSelector()
    try:
        # Minimal launcher environment: don't inherit caller's secrets or
        # dynamic-loader/plugin config before the sandbox is installed.
        proc=subprocess.Popen([sys.executable,"-I",str(Path(__file__).resolve()),"--strict-launch",encoded,str(wfd)],
            stdin=subprocess.DEVNULL,stdout=subprocess.PIPE,stderr=subprocess.PIPE,close_fds=True,
            pass_fds=(wfd,),start_new_session=True,env={"PATH":"/usr/bin:/bin","LANG":"C.UTF-8"})
        os.close(wfd);wfd=-1
        assert proc.stdout is not None and proc.stderr is not None
        selector.register(proc.stdout,selectors.EVENT_READ,out)
        selector.register(proc.stderr,selectors.EVENT_READ,err)
        deadline=time.monotonic()+limits.timeout_seconds
        next_scan=0.
        # A parser may close both log streams and keep writing files.
        # Enforce the staged-output budget until the process actually exits.
        while selector.get_map() or proc.poll() is None:
            remaining=deadline-time.monotonic()
            if remaining<=0:raise subprocess.TimeoutExpired(argv,limits.timeout_seconds,bytes(out),bytes(err))
            now=time.monotonic()
            if now>=next_scan:
                _monitor_staging_outputs(cfg["write_paths"],limits)
                next_scan=now+0.05
            for key,_ in selector.select(min(remaining,0.05)):
                data=os.read(key.fd,min(65536,limits.log_bytes+1-len(out)-len(err)))
                if not data:
                    selector.unregister(key.fileobj)
                    continue
                if len(out)+len(err)+len(data)>limits.log_bytes:
                    raise StrictWorkerFailure("Strict import worker exceeded combined log budget")
                key.data.extend(data)
        remaining=deadline-time.monotonic()
        if remaining<=0:raise subprocess.TimeoutExpired(argv,limits.timeout_seconds,bytes(out),bytes(err))
        code=proc.wait(timeout=remaining)
        _monitor_staging_outputs(cfg["write_paths"],limits)
        receipt=os.read(rfd,64)
        stdout=out.decode("utf-8","replace");stderr=err.decode("utf-8","replace")
        if receipt!=b"STRICT_READY_V1":
            raise StrictIsolationUnavailable(f"Strict worker did not establish isolation: {stderr[:4096]}")
        return subprocess.CompletedProcess(list(argv),code,stdout,stderr)
    except BaseException:
        if proc is not None:_stop(proc)
        raise
    finally:
        selector.close()
        if proc is not None:
            if proc.stdout:proc.stdout.close()
            if proc.stderr:proc.stderr.close()
        if wfd>=0:os.close(wfd)
        os.close(rfd)

if __name__=="__main__":
    if len(sys.argv)==4 and sys.argv[1]=="--strict-launch":
        raise SystemExit(_launch(sys.argv[2],int(sys.argv[3])))
    available, message=strict_isolation_available()
    print(message)
    raise SystemExit(0 if available else 1)
