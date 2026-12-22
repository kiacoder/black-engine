"""Explicit, trusted-local .blend -> GLB -> native Black Engine .bchar bridge."""
import argparse
import hashlib
import json
import os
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
        if f.read(17) != PIN_HEADER:
            fail("UNSUPPORTED_HEADER", "Only uncompressed Blender 5.2 file format v1 is qualified")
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

def environment(stage):
    # Use only OS variables, not user Python/addon/config paths. Startup
    # files/config are independently disabled by the factory-startup switch.
    keys = ("SystemRoot", "WINDIR", "SystemDrive", "COMSPEC", "PATHEXT",
            "PROCESSOR_ARCHITECTURE", "NUMBER_OF_PROCESSORS", "PROGRAMDATA",
            "LD_LIBRARY_PATH", "LANG")
    env = {k: os.environ[k] for k in keys if k in os.environ and k != "LD_LIBRARY_PATH"}
    for var in ("HOME", "USERPROFILE", "APPDATA", "LOCALAPPDATA", "TEMP", "TMP", "TMPDIR",
                "BLENDER_USER_CONFIG", "BLENDER_USER_SCRIPTS", "BLENDER_USER_DATAFILES"):
        d = stage / ("env-" + var.lower())
        d.mkdir(exist_ok=True)
        env[var] = str(d)
    if os.name == "nt":
        win = Path(os.environ["SystemRoot"])
        env["PATH"] = str(win / "System32") + ";" + str(win)
    else:
        env["PATH"] = "/usr/bin:/bin"
    return env

def run_bounded(args, stage, env, seconds, label, capped=()):
    log = stage / (label + ".log")
    with log.open("wb") as stream:
        try:
            proc = subprocess.Popen([str(x) for x in args], cwd=stage, env=env,
                stdin=subprocess.DEVNULL, stdout=stream, stderr=subprocess.STDOUT,
                shell=False)
        except OSError as e:
            fail("PROCESS_START_FAILED", f"{label} startup failed: {e}")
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
            if proc.poll() is None:
                proc.kill()
                proc.wait()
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

def bridge(source, root, output, blender, cook, player, mode, timeout):
    source, rel = within_root(source, root)
    blender, cook = checked_regular(blender), checked_regular(cook)
    if player is not None:
        player = checked_regular(player)
    output = Path(os.path.abspath(output))
    if output.suffix.lower() != ".bchar":
        fail("UNSUPPORTED_OUTPUT", "Expected a new .bchar destination")
    check_no_links(output.parent)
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
        sha = snapshot(source, local_source)
        blocks = preflight(local_source)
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
        if audit.get("status") != "ok" or audit.get("version") != [5,2,2]:
            fail("BLENDER_VERSION", "Unexpected worker receipt/version")
        doc = validate_glb(glb)
        if mode == "animated" and not doc.get("animations"):
            fail("MISSING_ANIMATION", "Requested animation, but GLB contains no animation")
        if mode == "static" and any(doc.get(x) for x in ("animations","skins")):
            fail("UNEXPECTED_ANIMATION", "Static export unexpectedly carries rig or animation")
        args = [cook, "cook-static", glb, cooked] if mode == "static" else [cook,"cook",glb,cooked,"--hz","120"]
        cooked_report = run_bounded(args, stage, env, timeout, "cook", [(cooked, MAX_COOK)])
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
            "blender":audit, "glb_sha256":glb_hash, "cooked_sha256":digest(cooked),
            "cooked_bytes":cooked.stat().st_size, "mode":mode,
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
    p.add_argument("--trusted-local-project", action="store_true", required=True,
        help="Required: this is not a hostile-file or OS sandbox")
    a = p.parse_args()
    try:
        if not 1 <= a.timeout <= 180:
            fail("INVALID_TIMEOUT","Timeout must be 1..180 seconds per process")
        print(json.dumps(bridge(a.source,a.project_root,a.output,a.blender,a.cook,a.player,a.mode,a.timeout),sort_keys=True))
    except (BridgeError, OSError, ValueError, KeyError) as e:
        print(json.dumps({"status":"error","code":getattr(e,"code","BRIDGE_FAILURE"),"message":str(e)}))
        return 2
    return 0

if __name__ == "__main__":
    sys.exit(main())
