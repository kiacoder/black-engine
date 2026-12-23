"""Supervise the actual OpenUSD SDK worker before publishing its output.

The ordinary subprocess path is resource-bounded, not a security sandbox.
The optional strict route uses the shared fail-closed OS isolation launcher.
No native SDK is imported by this supervisor.
"""
from pathlib import Path, PurePosixPath
import ctypes
import errno
import hashlib
import json
import math
import os
import re
import signal
import shutil
import sysconfig
import stat
import subprocess
import sys
import tempfile
import threading
import time
import zipfile

from usd_composition import (MAX_BYTES, MAX_IMAGE_BYTES, MAX_LAYERS, MAX_IMAGES,
                             DEPENDENCY_SUFFIXES, IMAGE_SUFFIXES, portable_relative, checked_path)

MAX_MANIFEST=1024*1024
MAX_SNAPSHOT=32*1024*1024
MAX_ARTIFACT=128*1024*1024
MAX_FRAMES=64
HEX=re.compile(r"[0-9a-f]{64}\Z")
_poll_sleep=time.sleep

class WorkerError(RuntimeError):
    pass

def require(test,reason):
    if not test:raise WorkerError(reason)

def link(path):
    info=path.lstat()
    return path.is_symlink() or bool(getattr(info,"st_file_attributes",0)&0x400)

def ordinary(path):
    try:
        info=path.lstat()
        return stat.S_ISREG(info.st_mode) and not link(path) and info.st_nlink==1
    except OSError:return False

def bounded_identity(path,max_bytes):
    require(ordinary(path),f"not an ordinary input/output file: {path.name}")
    digest=hashlib.sha256();size=0
    with path.open("rb") as f:
        while True:
            data=f.read(min(1024*1024,max_bytes+1-size))
            if not data:break
            size+=len(data)
            require(size<=max_bytes,"file byte budget exceeded")
            digest.update(data)
    require(size>0,"empty source/output file")
    return size,digest.hexdigest()

def validate_digest(value):
    return isinstance(value,str) and HEX.fullmatch(value) is not None

def exact_json(data):
    def pairs(items):
        out={}
        for k,v in items:
            require(k not in out,"duplicate worker manifest field")
            out[k]=v
        return out
    def invalid_constant(value):
        raise WorkerError("nonfinite worker JSON constant")
    return json.loads(data,object_pairs_hook=pairs,parse_constant=invalid_constant)

def validate_output(root,source,source_identity,artifact_limit,bake_skeleton=False,bake_step=None,native_skeleton=False):
    require(root.is_dir() and not link(root),"worker did not produce ordinary output directory")
    manifest_path=root/"manifest.json"
    bounded_identity(manifest_path,MAX_MANIFEST)
    meta=exact_json(manifest_path.read_bytes())
    require(isinstance(meta,dict) and meta.get("schema")=="black.usd-bridge.v1" and
            meta.get("route")=="optional-openusd-python-sdk" and meta.get("sdk_version")=="26.11",
            "unexpected worker manifest schema/route/version")
    require(set(meta)=={"schema","route","sdk_version","source_sha256","source_bytes","layer_dependencies",
                        "up_axis","meters_per_unit","time_codes_per_second","interpolation","default_time","frames"} | ({"deformation"} if bake_skeleton or native_skeleton else set()) | ({"animation_time_codes","normal_policy","shape_event_time_codes"} if native_skeleton else set()) | ({"bake_step_time_codes"} if bake_step is not None else set()),
            "unexpected manifest fields")
    if bake_skeleton:require(meta["deformation"] in {"usdskel-lbs-baked","usdskel-dqs-baked"},"unexpected skeletal bake receipt")
    if native_skeleton:
        require(meta["deformation"]=="usdskel-native-rig" and meta["normal_policy"] in {"weighted-joint-inverse-transposes","rigid-dqs-or-weighted-joint-inverse-transposes"},"unexpected native skeletal receipt")
        ts=meta["animation_time_codes"]
        require(isinstance(ts,list) and 2<=len(ts)<=MAX_FRAMES and all(type(t) in (float,int) and math.isfinite(t) and abs(t)<=1e9 for t in ts) and all(a<b for a,b in zip(ts,ts[1:])),"invalid native skeletal timeline")
        events=meta["shape_event_time_codes"]
        require(isinstance(events,list) and len(ts)<=len(events)<=256 and
                all(type(t) in (float,int) and math.isfinite(t) and ts[0]<=t<=ts[-1] for t in events) and
                all(a<b for a,b in zip(events,events[1:])) and set(ts)<=set(events),"invalid native shape event timeline")
    if bake_step is not None:require(type(meta["bake_step_time_codes"]) in (int,float) and meta["bake_step_time_codes"]==bake_step,"invalid skeletal resampling receipt")
    tcps=meta.get("time_codes_per_second");meters=meta.get("meters_per_unit")
    require(type(tcps) in {int,float} and math.isfinite(tcps) and 0<tcps<=1e6 and
            type(meters) in {int,float} and math.isfinite(meters) and 0<meters<=1e6 and
            meta.get("up_axis") in {"Y","Z"} and meta.get("interpolation")==("native-trs-tracks" if native_skeleton else "discrete-evaluated-samples")
            and type(meta.get("default_time")) is bool,"invalid worker coordinate/timeline metadata")
    n,digest=source_identity
    require(meta.get("source_sha256")==digest and meta.get("source_bytes")==n,
            "worker source identity mismatch")
    frames=meta.get("frames")
    require(isinstance(frames,list) and 1<=len(frames)<=MAX_FRAMES,"invalid frame count")
    if native_skeleton:require(len(frames)==1 and frames[0]["time_code"]==ts[0],"native rig requires exactly one GLB")
    names={"manifest.json"}
    size=0;previous=None
    for i,frame in enumerate(frames):
        require(isinstance(frame,dict) and set(frame)=={"file","bytes","sha256","seconds","time_code","parts"},
                "invalid frame record")
        parts=frame["parts"]
        require(isinstance(parts,list) and 1<=len(parts)<=4096 and
                all(isinstance(p,str) and 1<=len(p)<=8192 and p.startswith("/") for p in parts) and
                len(set(parts))==len(parts),"invalid frame part identity")
        name=frame.get("file")
        require(name==f"frame-{i:06d}.glb","unexpected frame filename or order")
        names.add(name)
        count=frame.get("bytes")
        require(type(count) is int and 0<count<=artifact_limit and validate_digest(frame.get("sha256")),
                "invalid frame byte/hash metadata")
        seconds=frame.get("seconds");tc=frame.get("time_code")
        require(type(seconds) in {int,float} and math.isfinite(seconds) and
                type(tc) in {int,float} and math.isfinite(tc) and
                math.isclose(seconds,tc/tcps,rel_tol=1e-12,abs_tol=1e-12) and
                (previous is None or seconds>previous),"invalid frame timeline")
        previous=seconds
        size+=count
        require(size<=artifact_limit,"worker output artifact budget exceeded")
        path=root/name
        require(bounded_identity(path,count)==(count,frame["sha256"]),"frame hash/size mismatch")
        with path.open("rb") as f:
            hdr=f.read(12)
        require(len(hdr)==12 and hdr[:4]==b"glTF" and int.from_bytes(hdr[4:8],"little")==2 and
                int.from_bytes(hdr[8:12],"little")==count,"malformed worker GLB header")
    require({p.name for p in root.iterdir()}==names,"unexpected worker output files")
    deps=meta.get("layer_dependencies")
    require(isinstance(deps,list) and 1<=len(deps)<=MAX_LAYERS+MAX_IMAGES,"invalid dependency count")
    seen=set();total=0
    with zipfile.ZipFile(source) if source.suffix.lower()==".usdz" else _NullContext() as archive:
        members={}
        if archive:
            for info in archive.infolist():
                key=info.filename
                require(key not in members,"duplicate archive member")
                members[key]=info
        for record in deps:
            require(isinstance(record,dict) and set(record)=={"file","bytes","sha256"},"invalid dependency receipt")
            rel=portable_relative(record["file"],require,DEPENDENCY_SUFFIXES)
            name=rel.as_posix();count=record["bytes"];d=record["sha256"]
            limit=MAX_IMAGE_BYTES if rel.suffix.lower() in IMAGE_SUFFIXES else MAX_BYTES
            require(name==record["file"] and name.casefold() not in seen and type(count) is int and 0<count<=limit
                    and validate_digest(d),"invalid dependency identity")
            seen.add(name.casefold());total+=count
            require(total<=MAX_BYTES,"aggregate dependency byte budget exceeded")
            if archive:
                info=members.get(name)
                require(info is not None and info.file_size==count and info.compress_type==zipfile.ZIP_STORED
                        and info.compress_size==count,"archive member identity mismatch")
                with archive.open(info) as f:
                    data=f.read(count+1)
                require(len(data)==count and hashlib.sha256(data).hexdigest()==d,"archive member digest mismatch")
            else:
                p=checked_path(source.parent,rel,require,link)
                require(bounded_identity(p,count)==(count,d),"source dependency hash/size changed")
        if archive:require(seen=={k.casefold() for k in members},"archive dependency closure mismatch")
        else:require(source.name.casefold() in seen,"missing original root identity")
    require(bounded_identity(source,MAX_SNAPSHOT)==source_identity,"source changed before publication")
    return meta

class _NullContext:
    def __enter__(self):return None
    def __exit__(self,*args):return None

def publish_no_replace(staged,out):
    require(not out.exists() and not out.is_symlink(),"output appeared during conversion")
    if os.name=="nt":
        # MoveFile on Windows is no-replace for os.rename.
        os.rename(staged,out)
        return
    if sys.platform=="linux":
        libc=ctypes.CDLL(None,use_errno=True)
        rename=getattr(libc,"renameat2",None)
        require(rename is not None,"atomic no-replace rename unavailable")
        rename.argtypes=(ctypes.c_int,ctypes.c_char_p,ctypes.c_int,ctypes.c_char_p,ctypes.c_uint)
        rename.restype=ctypes.c_int
        if rename(-100,os.fsencode(staged),-100,os.fsencode(out),1)!=0:
            e=ctypes.get_errno()
            if e in (errno.EINVAL,errno.ENOSYS,errno.EOPNOTSUPP,errno.EXDEV):
                raise WorkerError("destination filesystem lacks atomic no-replace publication; use a native Linux filesystem (not WSL DrvFS)")
            raise WorkerError("atomic no-replace publication failed: "+os.strerror(e))
        return
    raise WorkerError("atomic no-replace publication unsupported on this platform")

def worker_env(private):
    # No inherited plugin/asset resolver overrides, credentials or arbitrary
    # dynamic loader injection. Keep explicit SDK PYTHONPATH for the selected
    # trusted interpreter/qualified local wheel installation.
    keep={"PATH","SYSTEMROOT","WINDIR","COMSPEC","PATHEXT","PYTHONPATH","LANG","LC_ALL",
          "VIRTUAL_ENV","LD_LIBRARY_PATH"}
    env={k:v for k,v in os.environ.items() if k.upper() in keep}
    # LD_LIBRARY_PATH is not needed by pinned wheels; avoid custom native code.
    env.pop("LD_LIBRARY_PATH",None)
    env.update({"PYTHONNOUSERSITE":"1","PYTHONDONTWRITEBYTECODE":"1","PYTHONUNBUFFERED":"1",
                "PXR_WORK_THREAD_LIMIT":"2","OMP_NUM_THREADS":"2","OPENBLAS_NUM_THREADS":"1",
                "TMP":str(private),"TEMP":str(private),"TMPDIR":str(private)})
    return env

class WindowsJob:
    """Assign gated worker before any SDK import; kill tree on close."""
    def __init__(self,memory):
        from ctypes import wintypes as w
        class Basic(ctypes.Structure):
            _fields_=[("PerProcessUserTimeLimit",ctypes.c_int64),("PerJobUserTimeLimit",ctypes.c_int64),
                      ("LimitFlags",w.DWORD),("MinimumWorkingSetSize",ctypes.c_size_t),
                      ("MaximumWorkingSetSize",ctypes.c_size_t),("ActiveProcessLimit",w.DWORD),
                      ("Affinity",ctypes.c_size_t),("PriorityClass",w.DWORD),("SchedulingClass",w.DWORD)]
        class Io(ctypes.Structure):
            _fields_=[(x,ctypes.c_uint64) for x in ("ReadOperationCount","WriteOperationCount","OtherOperationCount",
                      "ReadTransferCount","WriteTransferCount","OtherTransferCount")]
        class Extended(ctypes.Structure):
            _fields_=[("BasicLimitInformation",Basic),("IoInfo",Io),("ProcessMemoryLimit",ctypes.c_size_t),
                      ("JobMemoryLimit",ctypes.c_size_t),("PeakProcessMemoryUsed",ctypes.c_size_t),("PeakJobMemoryUsed",ctypes.c_size_t)]
        self.k=ctypes.WinDLL("kernel32",use_last_error=True)
        self.k.CreateJobObjectW.argtypes=(ctypes.c_void_p,w.LPCWSTR)
        self.k.CreateJobObjectW.restype=w.HANDLE
        self.k.SetInformationJobObject.argtypes=(w.HANDLE,ctypes.c_int,ctypes.c_void_p,w.DWORD)
        self.k.SetInformationJobObject.restype=w.BOOL
        self.k.AssignProcessToJobObject.argtypes=(w.HANDLE,w.HANDLE)
        self.k.AssignProcessToJobObject.restype=w.BOOL
        self.k.TerminateJobObject.argtypes=(w.HANDLE,w.UINT)
        self.k.TerminateJobObject.restype=w.BOOL
        self.k.CloseHandle.argtypes=(w.HANDLE,);self.k.CloseHandle.restype=w.BOOL
        self.handle=self.k.CreateJobObjectW(None,None)
        require(bool(self.handle),"Windows Job Object creation failed")
        info=Extended()
        info.BasicLimitInformation.LimitFlags=0x2000|0x100|0x200|0x8  # kill on close, process/job memory, process count
        info.BasicLimitInformation.ActiveProcessLimit=1
        info.ProcessMemoryLimit=memory
        info.JobMemoryLimit=memory
        if not self.k.SetInformationJobObject(self.handle,9,ctypes.byref(info),ctypes.sizeof(info)):
            self.close()
            raise WorkerError("Windows Job Object limits unavailable")
    def attach(self,proc):
        require(bool(self.k.AssignProcessToJobObject(self.handle,proc._handle)),"Windows bounded job assignment failed")
    def kill(self):
        if self.handle:self.k.TerminateJobObject(self.handle,1)
    def close(self):
        if self.handle:self.k.CloseHandle(self.handle);self.handle=None

def bounded_run(argv,*,env,cwd,timeout,memory,log_limit):
    if os.name=="nt":
        job=WindowsJob(memory)
        kwargs={"creationflags":subprocess.CREATE_NEW_PROCESS_GROUP}
    elif sys.platform=="linux":
        job=None
        def limit_child():
            import resource
            resource.setrlimit(resource.RLIMIT_AS,(memory,memory))
            resource.setrlimit(resource.RLIMIT_FSIZE,(MAX_ARTIFACT,MAX_ARTIFACT))
            resource.setrlimit(resource.RLIMIT_CORE,(0,0))
            cpu=max(1,math.ceil(timeout*2))
            resource.setrlimit(resource.RLIMIT_CPU,(cpu,cpu))
        kwargs={"start_new_session":True,"preexec_fn":limit_child}
    else:raise WorkerError("bounded SDK worker unavailable on this OS")
    process=None;threads=[]
    buffers=[bytearray(),bytearray()];overflow=threading.Event();guard=threading.Lock()
    def read(stream,buf):
        try:
            while True:
                block=stream.read(4096)
                if not block:break
                with guard:
                    remaining=log_limit-sum(len(b) for b in buffers)
                    buf.extend(block[:max(remaining,0)])
                    if len(block)>remaining:overflow.set()
        finally:stream.close()
    def kill():
        if process is None:return
        if job:job.kill()
        else:
            try:os.killpg(process.pid,signal.SIGKILL)
            except ProcessLookupError:pass
        if process.poll() is None:process.kill()
    try:
        process=subprocess.Popen([*argv,"--worker-gate"],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,
                                 env=env,cwd=cwd,**kwargs)
        if job:job.attach(process)
        for stream,buf in zip((process.stdout,process.stderr),buffers):
            thread=threading.Thread(target=read,args=(stream,buf),daemon=True);thread.start();threads.append(thread)
        process.stdin.write(b"1");process.stdin.close()
        deadline=time.monotonic()+timeout
        while process.poll() is None:
            if overflow.is_set():raise WorkerError("SDK worker diagnostic output limit exceeded")
            if time.monotonic()>=deadline:raise WorkerError("SDK worker timed out")
            _poll_sleep(.02)
        for thread in threads:thread.join(.25)
        require(not overflow.is_set(),"SDK worker diagnostic output limit exceeded")
        result=subprocess.CompletedProcess(argv,process.returncode,bytes(buffers[0]).decode("utf-8","replace"),
                                           bytes(buffers[1]).decode("utf-8","replace"))
        return result
    finally:
        if process is not None:
            kill()
            try:process.wait(timeout=3)
            except subprocess.TimeoutExpired:pass
            for thread in threads:thread.join(.25)
            if process.stdin and not process.stdin.closed:process.stdin.close()
        if job:job.close()

def import_supervised(source,output,*,time_code=None,all_samples=False,timeout=60.,memory_mib=3072,
                      log_kib=256,artifact_mib=128,strict=False,bake_skeleton=False,bake_step=None,native_skeleton=False):
    require(0.01<=timeout<=3600 and 64<=memory_mib<=8192 and 1<=log_kib<=4096 and 1<=artifact_mib<=128,
            "invalid USD worker budget")
    if strict:
        require(sys.platform=="linux","strict SDK worker isolation is only available on supported Linux")
        require(timeout<=600,"strict SDK worker timeout exceeds 600-second ceiling")
    source=source.absolute();output=output.absolute()
    require(source.suffix.lower() in {".usd",".usda",".usdc",".usdz"},"unsupported source extension")
    require(output.parent.is_dir() and not output.exists() and not output.is_symlink(),"output must be new directory")
    identity=bounded_identity(source,MAX_SNAPSHOT)
    for k in ("PXR_PLUGINPATH_NAME","PXR_AR_DEFAULT_SEARCH_PATH"):
        require(not os.environ.get(k),"custom USD resolver/plugin environment prohibited")
    # Strict worker root must reside on a private native Linux filesystem.
    # Only verified artifacts later cross into the destination filesystem.
    with tempfile.TemporaryDirectory(prefix=".black-usd-worker-",dir=None if strict else output.parent) as temp:
        private=Path(temp).resolve()
        work=private/"work";work.mkdir()
        stage_out=work/"result"
        tmp=work/"tmp";tmp.mkdir()
        selected=source
        script=Path(__file__).with_name("usd_import_bridge.py").resolve()
        if strict:
            packaged=private/"input";packaged.mkdir()
            selected=packaged/source.name
            with source.open("rb") as f:
                selected.write_bytes(f.read(MAX_SNAPSHOT+1))
            require(bounded_identity(selected,MAX_SNAPSHOT)==identity,"strict input snapshot changed")
            # Trusted code files are copied to the private native filesystem,
            # separately read-only. WSL DrvFS is not used as a runtime grant.
            code=private/"code";code.mkdir()
            for filename in ("usd_import_bridge.py","usd_composition.py","usd_texture_material.py","usd_skeleton_bake.py","usd_skeleton_native.py","usd_morph_source.py","usd_rigid_stack.py"):
                original=script.with_name(filename)
                require(ordinary(original),"trusted USD worker script missing")
                shutil.copyfile(original,code/filename)
            script=code/"usd_import_bridge.py"
        argv=[sys.executable,str(script),
              str(selected),"--output",str(stage_out),"--internal-worker","--worker-artifact-mib",str(artifact_mib)]
        if time_code is not None:argv.extend(("--time",str(time_code)))
        if all_samples:argv.append("--all-samples")
        if bake_skeleton:argv.append("--bake-skeleton")
        if native_skeleton:argv.append("--native-skeleton")
        if bake_step is not None:argv.extend(("--bake-step",str(bake_step)))
        env=worker_env(tmp)
        if strict:
            # Filled by the shared strict launcher; must never degrade to
            # ordinary subprocess execution when strict isolation is absent.
            try:
                from import_worker_isolation import StrictWorkerLimits,run_strict_worker
            except ImportError as e:
                raise WorkerError("strict SDK worker isolation helper unavailable") from e
            runtime=set()
            for value in (sysconfig.get_path("stdlib"),sysconfig.get_path("platstdlib"),
                          sysconfig.get_path("purelib"),sysconfig.get_path("platlib")):
                if value and Path(value).exists():runtime.add(Path(value).resolve())
            for value in env.get("PYTHONPATH","").split(os.pathsep):
                if not value:continue
                candidate=Path(value).resolve()
                require(candidate.is_dir() and (candidate/"pxr").is_dir() and
                        candidate not in {Path.home().resolve(),Path.cwd().resolve(),Path("/")},
                        "strict mode requires explicit trusted SDK package directory in PYTHONPATH")
                runtime.add(candidate)
            strict_env={"PYTHONPATH":env.get("PYTHONPATH",""),"OMP_NUM_THREADS":"2","OPENBLAS_NUM_THREADS":"1"}
            result=run_strict_worker(argv,private_root=private,cwd=work,read_paths=[packaged,code],write_paths=[work],
                                    runtime_read_paths=runtime,runtime_execute_paths=[Path(sys.executable).resolve()],
                                    env=strict_env,limits=StrictWorkerLimits(timeout_seconds=timeout,address_space_bytes=memory_mib*1024*1024,
                                                                     cpu_seconds=min(600,max(1,math.ceil(timeout*2))),
                                                                     file_bytes=MAX_ARTIFACT,log_bytes=log_kib*1024,
                                                                     process_limit=256,open_files=128,
                                                                     output_bytes=MAX_BYTES+artifact_mib*1024*1024+2*MAX_MANIFEST,
                                                                     output_entries=2048))
        else:
            result=bounded_run(argv,env=env,cwd=work,timeout=timeout,memory=memory_mib*1024*1024,log_limit=log_kib*1024)
        require(result.returncode==0,("strict " if strict else "")+"USD worker failed: "+(result.stderr or result.stdout).strip()[-4096:])
        meta=validate_output(stage_out,source,identity,artifact_mib*1024*1024,bake_skeleton,bake_step,native_skeleton)
        if strict:
            with tempfile.TemporaryDirectory(prefix=".black-usd-worker-",dir=output.parent) as transfer:
                copied=Path(transfer)/"result";copied.mkdir()
                for path in stage_out.iterdir():
                    require(ordinary(path),"strict worker output changed before transfer")
                    shutil.copyfile(path,copied/path.name)
                # Revalidate destination bytes and original identities after
                # the copy, then publish by no-replace rename on its filesystem.
                validate_output(copied,source,identity,artifact_mib*1024*1024,bake_skeleton,bake_step,native_skeleton)
                publish_no_replace(copied,output)
        else:
            publish_no_replace(stage_out,output)
        return meta
