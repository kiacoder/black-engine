"""Explicit, trusted-local .blend -> GLB -> native Black Engine .bchar bridge."""
import argparse
import hashlib
import json
import os
import re
from pathlib import Path
import shutil
import stat
import struct
import subprocess
import sys
import tempfile
import time

MAX_SOURCE = 128 * 1024 * 1024
MAX_GLTF = 128 * 1024 * 1024
MAX_COOK = 256 * 1024 * 1024
MAX_LOG = 1024 * 1024
MAX_BLOCKS = 2_000_000
PIN_HEADER = b"BLENDER17-01v0502"
# Each source format is qualified against exact runtime release/build tuples.
SOURCE_PROFILES={PIN_HEADER:((5,2,45),{((5,2,2),"d13f752e3b9c"),((5,3,0),"02f0899d78e3")}),
                 b"BLENDER17-01v0503":((5,3,31),{((5,3,0),"02f0899d78e3")})}

def source_profile(path):
    with path.open("rb") as f: header=f.read(17)
    if header not in SOURCE_PROFILES:
        fail("UNSUPPORTED_HEADER","Only exact Blender 5.2/5.3 file format v1 headers are qualified")
    return header,SOURCE_PROFILES[header]

def no_project_ancestry(path):
    # Blender 5.3 searches upwards for .blender_project before opening a file.
    # Do not let a user-selected output directory implicitly load a config.
    for directory in (path,*path.parents):
        if os.path.lexists(directory/".blender_project"):
            fail("PROJECT_CONFIGURATION","Staging/output ancestry contains a Blender project marker; use an output directory outside a Blender Project")
# Reject external library/reference placeholders, stored scripts/preferences,
# and external-resource-heavy datablock types before opening a file in Blender.
DENIED_CODES = {b"LI", b"ID", b"TX", b"USER", b"CF", b"MC", b"SO", b"VO", b"VF"}

class BridgeError(RuntimeError):
    def __init__(self, code, message):
        super().__init__(message)
        self.code = code

def fail(code, message):
    raise BridgeError(code, message)

def check_no_links(path):
    path = Path(os.path.abspath(path))
    for member in [path, *path.parents]:
        st = member.lstat()
        if stat.S_ISLNK(st.st_mode) or getattr(st, "st_file_attributes", 0) & 0x400:
            fail("UNSAFE_PATH", "Symbolic links or reparse points are not supported")
    return path

def checked_regular(path):
    p = check_no_links(path)
    if not stat.S_ISREG(p.stat().st_mode):
        fail("UNSAFE_PATH", "Expected a regular file")
    return p

def within_root(source, root):
    root = check_no_links(root)
    if not root.is_dir():
        fail("UNSAFE_PATH", "Project root must be a directory")
    source = checked_regular(source)
    if source.suffix.lower() != ".blend":
        fail("UNSUPPORTED_FORMAT", "Expected a .blend file")
    try:
        relative = source.relative_to(root)
    except ValueError:
        fail("UNSAFE_PATH", "Source is outside the authorized project root")
    return source, relative

def digest(path, limit=None):
    total = 0
    h = hashlib.sha256()
    with Path(path).open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            total += len(chunk)
            if limit is not None and total > limit:
                fail("SOURCE_LIMIT", "File exceeds hash budget")
            h.update(chunk)
    return h.hexdigest()

def preflight(path):
    """Bounded low-level uncompressed v1 envelope scan, not SDNA validation."""
    size = path.stat().st_size
    if size < 49 or size > MAX_SOURCE:
        fail("SOURCE_LIMIT", "Blend source exceeds size budget or is too small")
    with path.open("rb") as f:
        if f.read(17) not in SOURCE_PROFILES:
            fail("UNSUPPORTED_HEADER", "Only exact Blender 5.2/5.3 file format v1 headers are qualified")
        dna = False
        for n in range(MAX_BLOCKS):
            h = f.read(32)
            if len(h) != 32:
                fail("MALFORMED_BLEND", "Truncated datablock header")
            code, sdna, old, size_bytes, count = struct.unpack("<4siQqq", h)
            short = code.rstrip(b"\0")
            if size_bytes < 0 or count < 0 or sdna < 0 or size_bytes > size - f.tell():
                fail("MALFORMED_BLEND", "Invalid datablock extent")
            if short in DENIED_CODES:
                fail("UNSUPPORTED_DATABLOCK", "Forbidden source datablock: " + repr(short))
            if code == b"DNA1":
                if dna or not size_bytes:
                    fail("MALFORMED_BLEND", "Invalid SDNA placement")
                dna = True
            if code == b"ENDB":
                if size_bytes or count or not dna or f.tell() != size:
                    fail("MALFORMED_BLEND", "Invalid terminator or missing SDNA")
                return n + 1
            f.seek(size_bytes, 1)
        fail("SOURCE_LIMIT", "Blend datablock count exceeds budget")

def snapshot(src, dst):
    h = hashlib.sha256()
    total = 0
    with src.open("rb") as r, dst.open("xb") as w:
        for chunk in iter(lambda: r.read(1024 * 1024), b""):
            total += len(chunk)
            if total > MAX_SOURCE:
                fail("SOURCE_LIMIT", "Blend source exceeds snapshot budget")
            h.update(chunk)
            w.write(chunk)
    result = h.hexdigest()
    if digest(src, MAX_SOURCE) != result:
        fail("SOURCE_CHANGED", "Blend source changed during snapshot")
    return result

ZSTD_MAGIC=b"\x28\xb5\x2f\xfd"
MAX_ZSTD_FRAME=16*1024*1024
MAX_ZSTD_FRAMES=8192


def decode_zstd_frame(data, expected):
    """Use bounded exact-frame decode via optional versioned backend."""
    try:
        from compression import zstd
    except ImportError:
        try:
            import zstandard as zstd
        except ImportError:
            fail("COMPRESSION_DEPENDENCY","Compressed .blend requires Python 3.14 stdlib zstd or pinned zstandard 0.25.0")
        if zstd.__version__!="0.25.0":
            fail("COMPRESSION_DEPENDENCY","Require zstandard 0.25.0 on Python without stdlib zstd")
        try:
            info=zstd.get_frame_parameters(data)
            if info.content_size!=expected or info.dict_id or info.window_size>MAX_ZSTD_FRAME:
                fail("MALFORMED_COMPRESSED_BLEND","Unexpected Zstd frame content size/dictionary/window")
            out=zstd.ZstdDecompressor(max_window_size=MAX_ZSTD_FRAME).decompress(data,max_output_size=expected,allow_extra_data=False)
            if len(out)!=expected:
                fail("MALFORMED_COMPRESSED_BLEND","Incomplete or extra Zstd frame data")
            return out,"zstandard-0.25.0"
        except zstd.ZstdError as e:
            fail("MALFORMED_COMPRESSED_BLEND",str(e))
    try:
        info=zstd.get_frame_info(data)
        if info.decompressed_size!=expected or info.dictionary_id:
            fail("MALFORMED_COMPRESSED_BLEND","Unexpected Zstd frame content size/dictionary")
        d=zstd.ZstdDecompressor(options={zstd.DecompressionParameter.window_log_max:24})
        out=d.decompress(data,max_length=expected+1)
        if not d.eof or d.unused_data or len(out)!=expected:
            fail("MALFORMED_COMPRESSED_BLEND","Incomplete or extra Zstd frame data")
        return out,"stdlib-zstd"
    except (zstd.ZstdError,ValueError,EOFError) as e:
        fail("MALFORMED_COMPRESSED_BLEND",str(e))


def unpack_blend(source, destination, allow_compressed):
    """Read Blender seekable Zstd frames from exact bounded terminal table.
    Never pass compressed bytes to the Blender loader.
    """
    with source.open("rb") as f: magic=f.read(4)
    if magic!=ZSTD_MAGIC:
        source.rename(destination)
        return {"container":"raw","frames":0}
    with source.open("rb") as f:
        if not allow_compressed:
            fail("UNSUPPORTED_HEADER","Compressed .blend requires explicit --allow-compressed")
        size=source.stat().st_size
        if size<17 or size>MAX_SOURCE:
            fail("SOURCE_LIMIT","Compressed source size outside budget")
        f.seek(-9,2)
        count,descriptor,footer=struct.unpack("<IBI",f.read(9))
        # Blender writes a no-checksum seek table in a terminal skippable
        # frame. Refuse external wrappers/unknown flags and trailing data.
        if not 1<=count<=MAX_ZSTD_FRAMES or descriptor!=0 or footer!=0x8F92EAB1:
            fail("MALFORMED_COMPRESSED_BLEND","Missing or unsupported Blender seek-table footer")
        payload=8*count+9;table_offset=size-payload-8
        if table_offset<=0:fail("MALFORMED_COMPRESSED_BLEND","Bad seek table size")
        f.seek(table_offset)
        sid,length=struct.unpack("<II",f.read(8))
        if sid!=0x184D2A5E or length!=payload:
            fail("MALFORMED_COMPRESSED_BLEND","Bad Blender seek-table header")
        frames=[struct.unpack("<II",f.read(8)) for _ in range(count)]
        if (any(not 1<=c<=MAX_ZSTD_FRAME or not 1<=d<=MAX_ZSTD_FRAME for c,d in frames)
            or sum(c for c,d in frames)!=table_offset or sum(d for c,d in frames)>MAX_SOURCE):
            fail("SOURCE_LIMIT","Compressed frame extents or aggregate decode budget invalid")
        f.seek(0)
        backend=None
        with destination.open("xb") as w:
            for c,d in frames:
                data=f.read(c)
                if len(data)!=c or not data.startswith(ZSTD_MAGIC):
                    fail("MALFORMED_COMPRESSED_BLEND","Seek table points outside Zstd frame")
                raw,backend=decode_zstd_frame(data,d)
                w.write(raw)
            if f.tell()!=table_offset:fail("MALFORMED_COMPRESSED_BLEND","Incorrect seek table offset")
    source.unlink()
    return {"container":"blender-seekable-zstd","frames":count,"decoder":backend}

def environment(stage):
    # Use only OS variables, not user Python/addon/config paths. Startup
    # files/config are independently disabled by the factory-startup switch.
    keys = ("SystemRoot", "WINDIR", "SystemDrive", "COMSPEC", "PATHEXT",
            "PROCESSOR_ARCHITECTURE", "NUMBER_OF_PROCESSORS", "PROGRAMDATA",
            "LD_LIBRARY_PATH", "LANG")
    env = {k: os.environ[k] for k in keys if k in os.environ and k != "LD_LIBRARY_PATH"}
    for var in ("HOME", "USERPROFILE", "APPDATA", "LOCALAPPDATA", "TEMP", "TMP", "TMPDIR",
                "BLENDER_USER_CONFIG", "BLENDER_USER_SCRIPTS", "BLENDER_USER_DATAFILES", "BLENDER_USER_EXTENSIONS"):
        d = stage / ("env-" + var.lower())
        d.mkdir(exist_ok=True)
        env[var] = str(d)
    if os.name == "nt":
        win = Path(os.environ["SystemRoot"])
        env["PATH"] = str(win / "System32") + ";" + str(win)
    else:
        env["PATH"] = "/usr/bin:/bin"
    return env

def make_windows_job(proc):
    """Bound Windows process-tree committed memory and terminate on close."""
    import ctypes
    from ctypes import wintypes
    class Basic(ctypes.Structure):
        _fields_=[("process_time",ctypes.c_int64),("job_time",ctypes.c_int64),
            ("flags",wintypes.DWORD),("min_ws",ctypes.c_size_t),("max_ws",ctypes.c_size_t),
            ("active_limit",wintypes.DWORD),("affinity",ctypes.c_size_t),
            ("priority",wintypes.DWORD),("scheduling",wintypes.DWORD)]
    class IO(ctypes.Structure):
        _fields_=[(x,ctypes.c_uint64) for x in ("reads","writes","other","read_bytes","write_bytes","other_bytes")]
    class Extended(ctypes.Structure):
        _fields_=[("basic",Basic),("io",IO),
            ("process_memory",ctypes.c_size_t),("job_memory",ctypes.c_size_t),
            ("peak_process_memory",ctypes.c_size_t),("peak_job_memory",ctypes.c_size_t)]
    k=ctypes.WinDLL("kernel32",use_last_error=True)
    k.CreateJobObjectW.argtypes=[ctypes.c_void_p,wintypes.LPCWSTR]
    k.CreateJobObjectW.restype=wintypes.HANDLE
    k.SetInformationJobObject.argtypes=[wintypes.HANDLE,ctypes.c_int,ctypes.c_void_p,wintypes.DWORD]
    k.SetInformationJobObject.restype=wintypes.BOOL
    k.AssignProcessToJobObject.argtypes=[wintypes.HANDLE,wintypes.HANDLE]
    k.AssignProcessToJobObject.restype=wintypes.BOOL
    k.CloseHandle.argtypes=[wintypes.HANDLE]
    k.CloseHandle.restype=wintypes.BOOL
    handle=k.CreateJobObjectW(None,None)
    if not handle: raise ctypes.WinError(ctypes.get_last_error())
    limits=Extended()
    # KILL_ON_JOB_CLOSE, PROCESS_MEMORY, JOB_MEMORY.
    limits.basic.flags=0x2000|0x100|0x200
    limits.process_memory=4*1024**3; limits.job_memory=6*1024**3
    if not k.SetInformationJobObject(handle,9,ctypes.byref(limits),ctypes.sizeof(limits)):
        code=ctypes.get_last_error();k.CloseHandle(handle);raise ctypes.WinError(code)
    if not k.AssignProcessToJobObject(handle,wintypes.HANDLE(int(proc._handle))):
        code=ctypes.get_last_error();k.CloseHandle(handle);raise ctypes.WinError(code)
    return lambda: k.CloseHandle(handle)


def apply_posix_limits():
    import resource
    # Address-space limit is intentionally higher than the Windows committed
    # memory cap; Blender's virtual maps need not be physically resident.
    for what,limit in ((resource.RLIMIT_AS,8*1024**3),
        (resource.RLIMIT_FSIZE,MAX_COOK),(resource.RLIMIT_CORE,0)):
        _soft,hard=resource.getrlimit(what)
        if hard!=resource.RLIM_INFINITY:limit=min(limit,hard)
        resource.setrlimit(what,(limit,limit))

def run_bounded(args, stage, env, seconds, label, capped=()):
    log = stage / (label + ".log")
    with log.open("wb") as stream:
        try:
            options={} if os.name=="nt" else {"start_new_session":True,"preexec_fn":apply_posix_limits}
            proc = subprocess.Popen([str(x) for x in args], cwd=stage, env=env,
                stdin=subprocess.DEVNULL, stdout=stream, stderr=subprocess.STDOUT,
                shell=False,**options)
        except (OSError,subprocess.SubprocessError) as e:
            fail("PROCESS_START_FAILED", f"{label} startup failed: {e}")
        close_job=None
        try:
            if os.name=="nt":
                close_job=make_windows_job(proc)
        except OSError as e:
            proc.kill();proc.wait()
            fail("CONTAINMENT_FAILED",f"{label} Windows job assignment failed: {e}")
        deadline = time.monotonic() + seconds
        try:
            while proc.poll() is None:
                if time.monotonic() >= deadline:
                    fail("TIMEOUT", f"{label} exceeded timeout")
                if log.stat().st_size > MAX_LOG or any(
                    f.exists() and f.stat().st_size > cap for f, cap in capped):
                    fail("OUTPUT_LIMIT", f"{label} exceeded output budget")
                time.sleep(.05)
        finally:
            if close_job is not None:
                close_job()  # close always kills surviving descendants
            elif os.name!="nt":
                import signal
                try: os.killpg(proc.pid,signal.SIGKILL)
                except ProcessLookupError: pass
            if proc.poll() is None:
                proc.kill();proc.wait()
    if log.stat().st_size > MAX_LOG or any(f.exists() and f.stat().st_size > cap for f, cap in capped):
        fail("OUTPUT_LIMIT", f"{label} exceeded output budget")
    output = log.read_text(encoding="utf-8", errors="replace")
    if proc.returncode:
        # Keep diagnostic bounded and expose the worker's explicit reason.
        tail = output[-3500:]
        fail("PROCESS_FAILED", f"{label} exit={proc.returncode}: {tail}")
    return output

def validate_glb(path):
    size = path.stat().st_size
    if size < 28 or size > MAX_GLTF:
        fail("OUTPUT_LIMIT", "Generated GLB size invalid")
    with path.open("rb") as f:
        magic, version, declared = struct.unpack("<4sII", f.read(12))
        if (magic, version, declared) != (b"glTF", 2, size):
            fail("INVALID_GLB", "Bad GLB header")
        json_size, typ = struct.unpack("<I4s", f.read(8))
        if typ != b"JSON" or json_size > 8 * 1024 * 1024 or json_size > size - 20:
            fail("INVALID_GLB", "Bad GLB JSON chunk")
        try:
            doc = json.loads(f.read(json_size))
        except (ValueError, UnicodeError) as e:
            fail("INVALID_GLB", str(e))
    if not isinstance(doc, dict):
        fail("INVALID_GLB", "GLB JSON root must be an object")
    if not doc.get("meshes"):
        fail("EMPTY_GLB", "No mesh was exported")
    for key in ("buffers", "images"):
        records = doc.get(key, [])
        if not isinstance(records, list) or not all(isinstance(d, dict) for d in records):
            fail("INVALID_GLB", "Invalid " + key)
    if any("uri" in d for d in doc.get("buffers", []) + doc.get("images", [])):
        fail("EXTERNAL_GLB", "GLB must contain all texture and buffer data")
    extensions = doc.get("extensionsUsed", [])
    if not isinstance(extensions, list) or not all(isinstance(e, str) for e in extensions):
        fail("INVALID_GLB", "Invalid extensionsUsed")
    unknown = set(extensions) - {"KHR_texture_transform", "KHR_mesh_quantization"}
    if unknown:
        fail("UNSUPPORTED_GLTF_EXTENSION", str(sorted(unknown)))
    return doc

def check_export_accounting(doc,audit,mode):
    """No silent dropping of authored mesh instances/material map roles."""
    try:
        scenes=doc["scenes"];nodes=doc["nodes"];meshes=doc["meshes"]
        if len(scenes)!=1 or doc.get("scene",0)!=0:
            fail("GLB_SCENE_ACCOUNTING","Expected one active glTF scene")
        todo=list(scenes[0]["nodes"]);seen=set();parts=0;mesh_nodes=0
        assignments={};materials=doc.get("materials",[])
        while todo:
            i=todo.pop()
            if isinstance(i,bool) or not isinstance(i,int) or not 0<=i<len(nodes) or i in seen:
                fail("GLB_SCENE_ACCOUNTING","Invalid/repeated scene node")
            seen.add(i);node=nodes[i];todo.extend(node.get("children",[]))
            if "mesh" in node:
                j=node["mesh"]
                if not isinstance(j,int) or not 0<=j<len(meshes):
                    fail("GLB_SCENE_ACCOUNTING","Invalid mesh index")
                mesh_nodes+=1;parts+=len(meshes[j]["primitives"])
                name=node.get("name")
                if name in assignments:fail("GLB_MATERIAL_ACCOUNTING","Duplicate mesh node name")
                counts={}
                for primitive in meshes[j]["primitives"]:
                    if primitive.get("mode",4)!=4:
                        fail("GLB_MATERIAL_ACCOUNTING","Non-triangle glTF primitive")
                    k=primitive.get("material")
                    if k is not None and (isinstance(k,bool) or not isinstance(k,int) or not 0<=k<len(materials)):
                        fail("GLB_MATERIAL_ACCOUNTING","Invalid material index")
                    mat=materials[k].get("name","") if k is not None else ""
                    index=primitive.get("indices",primitive.get("attributes",{}).get("POSITION"))
                    if isinstance(index,bool) or not isinstance(index,int) or not 0<=index<len(doc["accessors"]):
                        fail("GLB_MATERIAL_ACCOUNTING","Invalid primitive accessor index")
                    count=doc["accessors"][index]["count"]
                    if not isinstance(count,int) or count<=0 or count%3:
                        fail("GLB_MATERIAL_ACCOUNTING","Invalid triangle count")
                    counts[mat]=counts.get(mat,0)+count//3
                assignments[name]=counts
        if mesh_nodes!=audit["mesh_objects"] or not parts:
            fail("GLB_SCENE_ACCOUNTING",f"Mesh instance count differs: source={audit['mesh_objects']} GLB={mesh_nodes}")
        if assignments!=audit["assignments"]:
            fail("GLB_MATERIAL_ACCOUNTING","Per-object material triangle assignment differs from Blender audit")
        roles={}
        for mat in doc.get("materials",[]):
            name=mat.get("name")
            if name in roles:fail("GLB_MATERIAL_ACCOUNTING","Ambiguous exported material name")
            pbr=mat.get("pbrMetallicRoughness",{})
            roles[name]=sorted(r for r,present in (
                ("baseColor","baseColorTexture" in pbr),
                ("metallicRoughness","metallicRoughnessTexture" in pbr),
                ("normal","normalTexture" in mat),
                ("emissive","emissiveTexture" in mat)) if present)
        for name,expected in audit["material_map_roles"].items():
            if roles.get(name)!=expected:
                fail("GLB_MATERIAL_ACCOUNTING","Texture role mismatch for "+name)
        # Blender skin names refer to armature object names; verify each
        # mesh's bound skin and exact distinct joint paths/sets.
        expected_owners=audit.get("skin_owners",{})
        expected_joints=audit.get("armature_joints",{})
        skins=doc.get("skins",[])
        if len(skins)!=len(expected_joints):
            fail("GLB_SKIN_ACCOUNTING","Independent armature count differs from source")
        actual_owners={};joint_ids=set();seen_skin_names=set()
        for skin in skins:
            name=skin["name"];joint_list=skin["joints"]
            if name in seen_skin_names or name not in expected_joints or not joint_list:
                fail("GLB_SKIN_ACCOUNTING","Invalid or duplicate skin name")
            seen_skin_names.add(name)
            roots=[i for i in seen if nodes[i].get("name")==name]
            if len(roots)!=1:fail("GLB_SKIN_ACCOUNTING","Ambiguous armature root")
            children=list(nodes[roots[0]].get("children",[]));descendants=set()
            while children:
                j=children.pop()
                if j in descendants:fail("GLB_SKIN_ACCOUNTING","Repeated armature descendant")
                descendants.add(j);children.extend(nodes[j].get("children",[]))
            if (len(set(joint_list))!=len(joint_list) or any(j not in descendants or j in joint_ids for j in joint_list)
                or sorted(nodes[j]["name"] for j in joint_list)!=expected_joints[name]):
                fail("GLB_SKIN_ACCOUNTING","Joint names/paths differ or palettes overlap")
            joint_ids.update(joint_list)
        for i in seen:
            node=nodes[i]
            if "mesh" not in node:continue
            if "skin" in node:
                j=node["skin"]
                if not isinstance(j,int) or not 0<=j<len(skins):
                    fail("GLB_SKIN_ACCOUNTING","Invalid mesh skin index")
                actual_owners[node["name"]]=skins[j]["name"]
        if actual_owners!=expected_owners:
            fail("GLB_SKIN_ACCOUNTING","Mesh/armature ownership differs")
        if mode=="animated" and len(doc.get("animations",[]))!=1:
            fail("GLB_ANIMATION_ACCOUNTING","Expected one scene-timeline clip")
        return parts
    except (KeyError,TypeError,IndexError) as e:
        fail("GLB_SCENE_ACCOUNTING","Invalid exported scene structure: "+str(e))


def check_native_accounting(report,parts,skins=None):
    m=re.search(r"^Parts: ([0-9]+)$",report,re.MULTILINE)
    if not m or int(m.group(1))!=parts:
        fail("NATIVE_PART_ACCOUNTING",f"Native cooker lost or duplicated mesh parts; expected {parts}")
    if skins is not None:
        m=re.search(r"^Skins: ([0-9]+)$",report,re.MULTILINE)
        if not m or int(m.group(1))!=skins:
            fail("NATIVE_SKIN_ACCOUNTING",f"Native cooker skin count differs; expected {skins}")

def bridge(source, root, output, blender, cook, player, mode, timeout, allow_compressed=False):
    source, rel = within_root(source, root)
    blender, cook = checked_regular(blender), checked_regular(cook)
    if player is not None:
        player = checked_regular(player)
    output = Path(os.path.abspath(output))
    if output.suffix.lower() != ".bchar":
        fail("UNSUPPORTED_OUTPUT", "Expected a new .bchar destination")
    check_no_links(output.parent)
    no_project_ancestry(output.parent)
    if not output.parent.is_dir():
        fail("UNSAFE_PATH", "Output parent must exist")
    if output.exists() or output.is_symlink():
        fail("OUTPUT_EXISTS", "Refusing to overwrite an existing destination")
    if source.stat().st_size > MAX_SOURCE:
        fail("SOURCE_LIMIT", "Blend source exceeds input budget")
    worker = Path(__file__).with_name("blender_bridge_worker.py").resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="black-blend-staging-", dir=output.parent) as tmp:
        stage = Path(tmp)
        local_source = stage / "source.blend"
        raw_source=stage/"source.snapshot"
        sha = snapshot(source, raw_source)
        compression=unpack_blend(raw_source,local_source,allow_compressed)
        blocks = preflight(local_source)
        header,(source_version,allowed_hosts)=source_profile(local_source)
        no_project_ancestry(stage)
        decoded_sha=digest(local_source,MAX_SOURCE)
        glb = stage / "source.glb"
        metadata = stage / "worker.json"
        cooked = stage / "asset.bchar"
        env = environment(stage)
        result = run_bounded([blender, "--background", "--factory-startup",
            "--disable-autoexec", "--python-exit-code", "17", "--python", worker,
            "--", local_source, glb, metadata, mode], stage, env, timeout, "blender",
            [(glb, MAX_GLTF), (metadata, MAX_LOG)])
        if not metadata.is_file() or not glb.is_file():
            fail("MISSING_OUTPUT", "Blender worker did not produce both validated artifacts")
        audit = json.loads(metadata.read_text(encoding="utf-8"))
        if (audit.get("status")!="ok" or (tuple(audit.get("version",[])),audit.get("build_hash")) not in allowed_hosts
            or tuple(audit.get("source_data_version",[]))!=source_version or audit.get("source_header")!=header.decode("ascii")):
            fail("BLENDER_VERSION", "Unexpected worker receipt or source/host pair")
        doc = validate_glb(glb)
        expected_parts = check_export_accounting(doc,audit,mode)
        if mode == "animated" and not doc.get("animations"):
            fail("MISSING_ANIMATION", "Requested animation, but GLB contains no animation")
        if mode == "static" and any(doc.get(x) for x in ("animations","skins")):
            fail("UNEXPECTED_ANIMATION", "Static export unexpectedly carries rig or animation")
        args = [cook, "cook-static", glb, cooked] if mode == "static" else [cook,"cook",glb,cooked,"--hz","120"]
        cooked_report = run_bounded(args, stage, env, timeout, "cook", [(cooked, MAX_COOK)])
        check_native_accounting(cooked_report,expected_parts,len(audit["armature_joints"]))
        if not cooked.is_file() or not 1 <= cooked.stat().st_size <= MAX_COOK:
            fail("MISSING_OUTPUT", "Native cook did not produce a valid-sized asset")
        glb_hash = digest(glb)
        # Re-read native asset after the staging copies of the authoring file
        # and GLB have been removed (never delete the user source).
        glb.unlink()
        local_source.unlink()
        run_bounded([cook,"inspect",cooked], stage, env, timeout, "inspect")
        if player:
            run_bounded([player,cooked],stage,env,timeout,"play")
        if digest(source, MAX_SOURCE) != sha:
            fail("SOURCE_CHANGED", "Blend source changed during bridge conversion")
        receipt = {"status":"ok", "route":"external-blender-glb-native-cook",
            "source":rel.as_posix(), "source_sha256":sha, "source_block_count":blocks,
            "source_compression":compression, "decoded_source_sha256":decoded_sha,
            "source_header":header.decode("ascii"),"source_data_version":source_version,
            "blender":audit, "glb_sha256":glb_hash, "cooked_sha256":digest(cooked),
            "cooked_bytes":cooked.stat().st_size, "mode":mode, "expected_native_parts":expected_parts,"expected_native_skins":len(audit["armature_joints"]),
            "animation_semantics":"Blender scene frame sampling, then native glTF curves" if mode=="animated" else "static",
            "runtime_verified":bool(player), "output":str(output),
            "native_summary":cooked_report[-3000:]}
        try:
            # One atomic exclusive link to a fully validated file, same volume.
            # Existing destination is never replaced. Unsupported FS fails closed.
            os.link(cooked, output)
        except FileExistsError:
            fail("OUTPUT_EXISTS", "Destination appeared during conversion")
        except OSError as e:
            fail("PUBLICATION_FAILED", f"Atomic exclusive file publication unavailable: {e}")
        return receipt

def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("source","project-root","output","blender","cook"):
        p.add_argument("--"+name, type=Path, required=True)
    p.add_argument("--player",type=Path)
    p.add_argument("--mode", choices=["static","animated"], required=True)
    p.add_argument("--timeout",type=int,default=120)
    p.add_argument("--allow-compressed",action="store_true",help="Opt into bounded Blender seekable-Zstd decode before loader")
    p.add_argument("--trusted-local-project", action="store_true", required=True,
        help="Required: this is not a hostile-file or OS sandbox")
    a = p.parse_args()
    try:
        if not 1 <= a.timeout <= 180:
            fail("INVALID_TIMEOUT","Timeout must be 1..180 seconds per process")
        print(json.dumps(bridge(a.source,a.project_root,a.output,a.blender,a.cook,a.player,a.mode,a.timeout,a.allow_compressed),sort_keys=True))
    except (BridgeError, OSError, ValueError, KeyError) as e:
        print(json.dumps({"status":"error","code":getattr(e,"code","BRIDGE_FAILURE"),"message":str(e)}))
        return 2
    return 0

if __name__ == "__main__":
    sys.exit(main())
