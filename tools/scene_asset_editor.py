#!/usr/bin/env python3
"""Transactional editor-facing library for qualified scene interchange routes.

The project is read-only. Registry and immutable cooked objects are a separate
directory owned by one trusted local user on a filesystem with advisory locks
and atomic same-directory rename. This is not a GUI or a security sandbox.
"""
from __future__ import annotations

import argparse
from contextlib import contextmanager
import hashlib
import json
import math
import os
from pathlib import Path, PurePosixPath
import re
import stat
import subprocess
import sys
import tempfile
import uuid
import warnings
from cli_diagnostics import Exit, add_verbose, configure

TOOLS = Path(__file__).resolve().parent
SCHEMA = "black.scene-editor.v1"
MAX_SOURCE = 256 * 1024**2
MAX_OBJECT = 512 * 1024**2
MAX_TOOL = 1024 * 1024**2
MAX_RECORD = 4 * 1024**2
MAX_REVISIONS = 32
MAX_DEPS = 256
HASH = re.compile(r"[0-9a-f]{64}")
ASSET = re.compile(r"[a-z0-9][a-z0-9_-]{0,63}")
UUID = re.compile(r"[0-9a-f]{32}")
FORMATS = {".usd": "usd", ".usda": "usd", ".usdc": "usd", ".usdz": "usd",
           ".blend": "blend", ".abc": "alembic"}
SUFFIX = {"usd": ".bgcache", "blend": ".bchar", "alembic": ".bgcache"}
def cooked_suffix(recipe):
    return ".bchar" if recipe.get("native_skeleton") else SUFFIX[recipe["format"]]

class Refused(RuntimeError):
    pass

class Cancelled(Refused):
    pass

def require(condition, message):
    if not condition:
        raise Refused(message)

def is_link(info):
    return stat.S_ISLNK(info.st_mode) or bool(getattr(info, "st_file_attributes", 0) & 0x400)

def ordinary(path, want_dir=False):
    """Refuse symlinks and Windows reparse points along the complete path."""
    path = Path(os.path.abspath(path))
    for p in reversed((path, *path.parents)):
        info = p.lstat()
        require(not is_link(info), f"link/reparse point refused: {p}")
    require(stat.S_ISDIR(info.st_mode) if want_dir else stat.S_ISREG(info.st_mode),
            f"unexpected file type: {path}")
    if not want_dir:
        require(info.st_nlink == 1, f"hard-linked input refused: {path}")
    return path

def relative(value):
    require(isinstance(value, str) and 1 <= len(value) <= 512,
            "invalid relative path")
    path = PurePosixPath(value)
    require(path.as_posix() == value and not path.is_absolute() and 1 <= len(path.parts) <= 16,
            "noncanonical relative path")
    for item in path.parts:
        require(item not in {".", ".."} and re.fullmatch(r"[A-Za-z0-9_. -]+", item)
                and not item.endswith((" ", "."))
                and item.split(".")[0].upper() not in {
                    "CON", "PRN", "AUX", "NUL", *(f"COM{i}" for i in range(1,10)),
                    *(f"LPT{i}" for i in range(1,10))}, "unsafe portable path")
    return path

def project_path(root, value):
    path = root.joinpath(*relative(value).parts)
    return ordinary(path)

def identity(path, limit, copy=None, checkpoint=None):
    """Read bounded ordinary file and detect changes during the read."""
    path = ordinary(path)
    before = path.stat()
    require(0 < before.st_size <= limit, f"file size outside limit: {path.name}")
    digest = hashlib.sha256()
    n = 0
    def key(info):
        return (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns)
    def same_stat(a,b):
        return key(a)==key(b) and a.st_ctime_ns==b.st_ctime_ns
    with path.open("rb") as f:
        opened=os.fstat(f.fileno())
        # Windows path stat and handle fstat expose different ctime meanings;
        # compare common file identity across APIs, ctime only within each API.
        require(key(opened)==key(before) and stat.S_ISREG(opened.st_mode) and opened.st_nlink==1,
                "file changed before open")
        while chunk := f.read(1024 * 1024):
            n += len(chunk)
            require(n <= limit, "file exceeds read budget")
            digest.update(chunk)
            if copy is not None:
                copy.write(chunk)
            if checkpoint is not None:
                checkpoint()
        require(same_stat(os.fstat(f.fileno()),opened), "file changed during read")
    require(same_stat(ordinary(path).stat(),before) and n == before.st_size,
            "file changed during read")
    return {"bytes": n, "sha256": digest.hexdigest()}

def canonical(value):
    return (json.dumps(value, sort_keys=True, separators=(",", ":"), ensure_ascii=True,
                       allow_nan=False) + "\n").encode("ascii")

def exact_json(data):
    def pairs(items):
        result = {}
        for k, v in items:
            require(k not in result, "duplicate JSON field")
            result[k] = v
        return result
    def bad(value):
        raise Refused("nonfinite JSON value")
    return json.loads(data, object_pairs_hook=pairs, parse_constant=bad)

def read_json(path):
    path = ordinary(path)
    with path.open("rb") as f:
        data = f.read(MAX_RECORD + 1)
    require(len(data) <= MAX_RECORD, "registry JSON exceeds budget")
    return exact_json(data)

def sync_dir(path):
    if os.name == "posix":
        fd = os.open(path, os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(fd)
        finally:
            os.close(fd)

def atomic_json(path, value):
    data = canonical(value)
    require(len(data) <= MAX_RECORD, "registry JSON exceeds budget")
    if os.path.lexists(path):
        ordinary(path)
    fd, name = tempfile.mkstemp(prefix=".scene-record-", dir=path.parent)
    stage = Path(name)
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        # Commit point. No partial JSON is ever published.
        os.replace(stage, path)
        try:
            sync_dir(path.parent)
        except OSError as exc:
            warnings.warn(f"metadata committed but directory durability unconfirmed: {exc}")
    finally:
        stage.unlink(missing_ok=True)

@contextmanager
def lock(path, wait=False):
    """OS-released advisory lock; no stale lock on process interruption."""
    if os.path.lexists(path):
        ordinary(path)
    with path.open("a+b") as f:
        if f.tell() == 0:
            f.write(b"\0"); f.flush()
        f.seek(0)
        if os.name == "nt":
            import msvcrt
            try:
                msvcrt.locking(f.fileno(), msvcrt.LK_LOCK if wait else msvcrt.LK_NBLCK, 1)
            except OSError as e:
                raise Refused("asset transaction busy") from e
            try:
                yield
            finally:
                f.seek(0)
                msvcrt.locking(f.fileno(), msvcrt.LK_UNLCK, 1)
        else:
            import fcntl
            try:
                fcntl.flock(f.fileno(), fcntl.LOCK_EX | (0 if wait else fcntl.LOCK_NB))
            except BlockingIOError as e:
                raise Refused("asset transaction busy") from e
            try:
                yield
            finally:
                fcntl.flock(f.fileno(), fcntl.LOCK_UN)

def create_dir(path):
    path.mkdir(exist_ok=True, mode=0o700)
    return ordinary(path, True)

def validate_hash(value):
    require(isinstance(value, str) and HASH.fullmatch(value), "invalid SHA-256")

def validate_identity(value, limit):
    require(isinstance(value, dict) and set(value) == {"bytes", "sha256"}
            and type(value["bytes"]) is int and 0 < value["bytes"] <= limit, "invalid file identity")
    validate_hash(value["sha256"])

def validate_record(record, name):
    require(isinstance(record, dict) and set(record) ==
            {"schema","name","asset_id","source","recipe","generation","active","revisions"},
            "invalid registry record")
    require(record["schema"] == SCHEMA and record["name"] == name and
            isinstance(record["asset_id"], str) and UUID.fullmatch(record["asset_id"]),
            "registry identity mismatch")
    relative(record["source"])
    recipe = record["recipe"]
    require(isinstance(recipe,dict) and set(recipe) in (
            {"format","trust","mode","allow_compressed","time","all_samples"},
            {"format","trust","mode","allow_compressed","time","all_samples","bake_skeleton"},
            {"format","trust","mode","allow_compressed","time","all_samples","bake_skeleton","bake_step"},
            {"format","trust","mode","allow_compressed","time","all_samples","native_skeleton"}),
            "invalid import recipe")
    require(recipe["format"] == FORMATS.get(Path(record["source"]).suffix.lower()) and
            recipe["trust"] in {"trusted-local", "strict"} and
            recipe["mode"] in {"static","animated"} and type(recipe["allow_compressed"]) is bool and
            type(recipe["all_samples"]) is bool and (recipe["time"] is None or
            (type(recipe["time"]) in {float,int} and math.isfinite(recipe["time"]) and abs(recipe["time"]) <= 1e9)),
            "invalid recipe options")
    require("bake_skeleton" not in recipe or (recipe["format"]=="usd" and recipe["bake_skeleton"] is True), "invalid skeletal bake recipe")
    require("native_skeleton" not in recipe or (recipe["format"]=="usd" and recipe["native_skeleton"] is True and recipe["all_samples"] and recipe["time"] is None),"invalid native skeletal recipe")
    step=recipe.get("bake_step")
    require(step is None or (recipe.get("bake_skeleton") and recipe["all_samples"] and type(step) in (float,int) and math.isfinite(step) and 0<step<=1e9),"invalid skeletal sampling step")
    require(not (recipe["time"] is not None and recipe["all_samples"]), "ambiguous USD time")
    require(type(record["generation"]) is int and record["generation"] > 0,
            "invalid registry generation")
    revisions = record["revisions"]
    require(isinstance(revisions,list) and 1 <= len(revisions) <= MAX_REVISIONS, "invalid history size")
    seen = set()
    for rev in revisions:
        require(isinstance(rev,dict) and set(rev)==
                {"id","source_identity","dependencies","tools","cooked","receipt"}, "invalid revision")
        validate_hash(rev["id"])
        require(rev["id"] not in seen, "duplicate revision")
        seen.add(rev["id"])
        validate_identity(rev["source_identity"],MAX_SOURCE)
        validate_identity(rev["cooked"],MAX_OBJECT)
        deps = rev["dependencies"]
        require(isinstance(deps,list) and 1 <= len(deps) <= MAX_DEPS, "invalid dependency list")
        keys = set()
        for d in deps:
            require(isinstance(d,dict) and set(d)=={"path","bytes","sha256"}, "invalid dependency")
            relative(d["path"]); validate_identity({"bytes":d["bytes"],"sha256":d["sha256"]},MAX_SOURCE)
            require(d["path"].casefold() not in keys, "duplicate dependency"); keys.add(d["path"].casefold())
        require(any(d["path"]==record["source"] and
                    {"bytes":d["bytes"],"sha256":d["sha256"]}==rev["source_identity"] for d in deps),
                "root dependency missing")
        require(isinstance(rev["tools"],dict) and 1 <= len(rev["tools"]) <= 20
                and all(isinstance(k,str) and len(k)<=128 for k in rev["tools"]), "invalid tool fingerprints")
        for t in rev["tools"].values(): validate_identity(t,MAX_TOOL)
        require(isinstance(rev["receipt"],dict), "invalid adapter receipt")
        body = {k:v for k,v in rev.items() if k != "id"}
        require(hashlib.sha256(canonical(body)).hexdigest()==rev["id"], "revision identity mismatch")
    require(record["active"] in seen, "active revision not found")
    return record

def active(record):
    return next(rev for rev in record["revisions"] if rev["id"]==record["active"])

def tool_fingerprints(recipe, options, checkpoint=None):
    kind=recipe["format"]
    binaries = {"usd": ("cache",), "alembic": ("cache",),
                "blend": ("blender","cook","player")}[kind]
    if recipe.get("native_skeleton"):binaries=("cook","player")
    scripts = {"usd": ("usd_import_bridge.py", "usd_composition.py", "usd_texture_material.py",
                       "usd_worker_supervisor.py","usd_bridge_requirements.txt","cook_geometry_cache.py"),
               "blend": ("blender_asset_bridge.py","blender_bridge_worker.py","blender_zstd_requirements.txt"),
               "alembic": ("alembic_import_isolated.py",)}[kind]
    result = {}
    for key in binaries:
        path = getattr(options,key,None)
        require(path is not None, f"--{key} is required")
        p = Path(path).resolve(strict=True)
        require(os.access(p,os.X_OK), f"--{key} is not executable")
        result["binary:"+key] = identity(p,MAX_TOOL,checkpoint=checkpoint)
    if kind != "alembic" or recipe["trust"]=="strict":
        result["python"] = identity(Path(sys.executable).resolve(strict=True),MAX_TOOL,checkpoint=checkpoint)
    if recipe.get("bake_skeleton") or recipe.get("native_skeleton"):scripts += ("usd_skeleton_bake.py","usd_morph_source.py")
    if recipe.get("native_skeleton"):scripts += ("usd_skeleton_native.py","usd_rigid_stack.py")
    if recipe["trust"]=="strict":
        scripts += ("import_worker_isolation.py",)
    for script in scripts:
        result["adapter:"+script] = identity(TOOLS/script,MAX_TOOL,checkpoint=checkpoint)
    result["editor-schema"] = identity(Path(__file__).resolve(),MAX_TOOL,checkpoint=checkpoint)
    return result

def source_dependencies(root, source, root_identity, manifest=None, checkpoint=None):
    result = [{"path": source, **root_identity}]
    if manifest is not None and Path(source).suffix.lower()!=".usdz":
        parent = PurePosixPath(source).parent
        for d in manifest["layer_dependencies"]:
            rel = (parent / relative(d["file"])).as_posix()
            relative(rel)
            actual=identity(project_path(root,rel),MAX_SOURCE,checkpoint=checkpoint)
            require(actual=={"bytes":d["bytes"],"sha256":d["sha256"]},
                    f"USD dependency changed before publication: {rel}")
            if rel==source:
                require(actual==root_identity,"root USD identity differs")
            else:
                result.append({"path":rel,**actual})
    require(len(result)<=MAX_DEPS and len({d["path"].casefold() for d in result})==len(result),
            "dependency budget/identity collision")
    return sorted(result, key=lambda d:d["path"])

def stale_reasons(root, record, revision, current_tools=None, checkpoint=None):
    reasons = []
    for d in revision["dependencies"]:
        try:
            ident=identity(project_path(root,d["path"]),MAX_SOURCE,checkpoint=checkpoint)
            if ident != {"bytes":d["bytes"],"sha256":d["sha256"]}:
                reasons.append("changed:"+d["path"])
        except Cancelled:
            raise
        except (OSError,Refused):
            reasons.append("missing-or-unsafe:"+d["path"])
    if current_tools is not None:
        reasons += ["tool-changed:"+k for k in sorted(set(current_tools)|set(revision["tools"]))
                    if current_tools.get(k)!=revision["tools"].get(k)]
    return reasons

class Operation:
    def __init__(self, base):
        self.base=base
        self.id=uuid.uuid4().hex
        self.request=base/("cancel-"+self.id)
        self.marker=base/"operation.json"
        self.commit_lock=base/"publish.lock"
    def __enter__(self):
        with lock(self.commit_lock,True):
            # writer lock held; a prior process may have crashed. Stale
            # marker can be replaced because a new nonce is used.
            atomic_json(self.marker,{"id":self.id})
        return self
    def check(self):
        if self.request.exists():
            raise Cancelled("cancelled before publication")
    def publish(self, callback):
        with lock(self.commit_lock,True):
            self.check()
            callback()
            self.marker.unlink(missing_ok=True)
    def __exit__(self,*_):
        with lock(self.commit_lock,True):
            self.marker.unlink(missing_ok=True)
            self.request.unlink(missing_ok=True)

def cancel(base):
    with lock(base/"publish.lock",True):
        # Never report a cancelled live transaction solely from a stale
        # crash marker: an active transaction also holds the writer lock.
        try:
            with lock(base/"writer.lock"):
                idle=True
        except Refused:
            idle=False
        require(not idle,"no active operation")
        marker=base/"operation.json"
        require(marker.is_file(),"no active operation")
        op=read_json(marker)
        require(set(op)=={"id"} and isinstance(op["id"],str) and UUID.fullmatch(op["id"]),
                "invalid operation marker")
        # A stale marker is harmless: a later operation has a distinct nonce.
        p=base/("cancel-"+op["id"])
        if not p.exists():
            with p.open("xb") as f:
                f.write(b"cancel\n")
        return {"status":"cancel-requested","operation":op["id"],
                "semantics":"current bounded converter phase may finish; no subsequent publication"}

def last_json(stdout):
    for line in reversed(stdout.splitlines()):
        if line.startswith("{"):
            return exact_json(line)
    raise Refused("converter did not return a JSON receipt")

def invoke(args, stage, operation, label, timeout=1000):
    """Existing supervisors own parser process trees. Never kill their parent
    merely on a cancellation sentinel; allow bounded phase to unwind first."""
    operation.check()
    log = stage/(label+".log")
    with log.open("xb") as f:
        result=subprocess.run([str(x) for x in args],cwd=stage,stdin=subprocess.DEVNULL,
                              stdout=f,stderr=subprocess.STDOUT,timeout=timeout)
    require(log.stat().st_size<=2*1024**2,"converter diagnostic exceeded limit")
    stdout=log.read_text("utf-8",errors="replace")
    operation.check()
    require(result.returncode==0,f"{label} exited {result.returncode}: {stdout[-4000:]}")
    return stdout

def convert(root, source, recipe, options, stage, operation, initial):
    src=project_path(root,source)
    kind=recipe["format"]
    strict=recipe["trust"]=="strict"
    candidate=stage/("candidate"+cooked_suffix(recipe))
    manifest=None
    def binary(key): return Path(getattr(options,key)).resolve(strict=True)
    if kind=="usd":
        output=stage/"usd"
        args=[sys.executable,TOOLS/"usd_import_bridge.py",src,"--output",output]
        if recipe["all_samples"]: args.append("--all-samples")
        if recipe.get("bake_skeleton"): args.append("--bake-skeleton")
        if recipe.get("native_skeleton"): args.append("--native-skeleton")
        if recipe.get("bake_step") is not None:args.extend(["--bake-step",str(recipe["bake_step"])])
        if recipe["time"] is not None:args.extend(["--time",str(recipe["time"])])
        if strict:args.append("--strict-isolation")
        invoke(args,stage,operation,"usd-worker",120)
        manifest=read_json(output/"manifest.json")
        require(manifest["source_sha256"]==initial["sha256"] and manifest["source_bytes"]==initial["bytes"],
                "USD source receipt differs")
        if recipe.get("native_skeleton"):
            require(manifest.get("deformation")=="usdskel-native-rig" and len(manifest["frames"])==1,"missing native skeletal receipt")
            frame=manifest["frames"][0]
            require(frame["file"]=="frame-000000.glb","invalid native skeletal artifact")
            glb=output/frame["file"]
            require(identity(glb,MAX_OBJECT,checkpoint=operation.check)=={"bytes":frame["bytes"],"sha256":frame["sha256"]},"native skeletal artifact identity differs")
            invoke([binary("cook"),"cook",glb,candidate,"--hz","120"],stage,operation,"usd-rig-cook",650)
            glb.unlink()
            report=invoke([binary("player"),candidate,"--frames","31"],stage,operation,"usd-rig-play",300)
            require("SELF_CONTAINED_CPU_PLAYBACK PASS" in report,"native skeletal playback missing")
            receipt={"route":manifest["route"],"sdk_version":manifest["sdk_version"],
                     "deformation":"usdskel-native-rig","interpolation":manifest["interpolation"],"normal_policy":manifest["normal_policy"],
                     "samples":len(manifest.get("shape_event_time_codes",manifest["animation_time_codes"]))}
            declared=None
        else:
            report=last_json(invoke([sys.executable,TOOLS/"cook_geometry_cache.py",
                                     output/"manifest.json","--cache-exe",binary("cache"),"--output",candidate],
                                    stage,operation,"usd-cook",650))
            require(report["source_sha256"]==initial["sha256"],"USD cook source binding differs")
            receipt={"route":manifest["route"],"sdk_version":manifest["sdk_version"],
                     "samples":len(manifest["frames"]), "interpolation":manifest["interpolation"]}
            if recipe.get("bake_skeleton"):
                require(manifest.get("deformation") in {"usdskel-lbs-baked","usdskel-dqs-baked"} and report.get("deformation")==manifest["deformation"],"missing explicit skeletal bake provenance")
                receipt["deformation"]=manifest["deformation"]
                if recipe.get("bake_step") is not None:
                    require(manifest.get("bake_step_time_codes")==recipe["bake_step"] and report.get("bake_step_time_codes")==recipe["bake_step"],"skeletal resampling receipt differs")
                    receipt["bake_step_time_codes"]=recipe["bake_step"]
            else:require("deformation" not in manifest,"unexpected skeletal bake")
            declared=report["cache_sha256"]
    elif kind=="blend":
        args=[sys.executable,TOOLS/"blender_asset_bridge.py","--source",src,"--project-root",root,
              "--output",candidate,"--blender",binary("blender"),"--cook",binary("cook"),
              "--player",binary("player"),"--mode",recipe["mode"],"--trusted-local-project"]
        if recipe["allow_compressed"]:args.append("--allow-compressed")
        if strict:args.append("--strict-isolation")
        report=last_json(invoke(args,stage,operation,"blend-worker",650))
        require(report["source_sha256"]==initial["sha256"] and report["runtime_verified"],
                "Blender source/runtime receipt differs")
        receipt={k:report[k] for k in ("route","source_header","source_data_version",
                                      "mode","worker_isolation","expected_native_parts","expected_native_skins")}
        receipt["blender_version"]=report["blender"]["version"]
        receipt["blender_build"]=report["blender"]["build_hash"]
        declared=report["cooked_sha256"]
    else:
        snapshot=stage/"source.abc"
        with snapshot.open("xb") as f:
            require(identity(src,MAX_SOURCE,copy=f,checkpoint=operation.check)==initial,
                    "Alembic source changed before snapshot")
        if strict:
            invoke([sys.executable,TOOLS/"alembic_import_isolated.py","--cli",binary("cache"),
                    snapshot,candidate],stage,operation,"abc-isolated",300)
        else:
            invoke([binary("cache"),"alembic-cook",snapshot,candidate],stage,operation,"abc-cook",300)
        snapshot.unlink()
        invoke([binary("cache"),"stream-play",candidate],stage,operation,"abc-play",300)
        receipt={"route":"native-alembic-ogawa","isolation":recipe["trust"]}
        declared=None
    cooked=identity(candidate,MAX_OBJECT,checkpoint=operation.check)
    if declared is not None: require(cooked["sha256"]==declared,"native output digest differs")
    if kind=="usd" and not recipe.get("native_skeleton"):
        invoke([binary("cache"),"stream-play",candidate],stage,operation,"usd-play",300)
    # Native Blender bridge plays after deleting staged original / GLB;
    # native USD cooker also deletes private GLB inputs prior to play.
    deps=source_dependencies(root,source,initial,manifest,operation.check)
    require(identity(src,MAX_SOURCE,checkpoint=operation.check)==initial,"source changed before publication")
    return candidate,cooked,deps,receipt

class Registry:
    def __init__(self, store, name, create=True):
        require(isinstance(name,str) and ASSET.fullmatch(name),"invalid asset name")
        relative(name)
        self.name=name
        store=Path(os.path.abspath(store))
        ordinary(store.parent,True)
        directory=create_dir if create else lambda p:ordinary(p,True)
        self.store=directory(store)
        self.base=directory(self.store/name)
        self.objects=directory(self.base/"objects")
        self.overlays=directory(self.base/"overlays")
        self.record=self.base/"record.json"
        self.writer=self.base/"writer.lock"
    def read(self):
        require(self.record.is_file(),"asset is not imported")
        return validate_record(read_json(self.record),self.name)
    def payload(self, record, rev=None, verify=True):
        rev=rev or active(record)
        path=self.objects/(rev["cooked"]["sha256"]+cooked_suffix(record["recipe"]))
        if verify:
            require(identity(path,MAX_OBJECT)==rev["cooked"],"immutable cooked artifact missing or corrupt")
        return path
    def resolution(self, record, revision=None):
        rev=revision or active(record)
        result={"asset_id":record["asset_id"],"revision":rev["id"],"generation":record["generation"],
                "path":str(self.payload(record,rev)),"cooked_sha256":rev["cooked"]["sha256"]}
        if cooked_suffix(record["recipe"])==".bchar":
            overlay=self.overlays/(rev["cooked"]["sha256"]+".bedit")
            result["overlay_path"]=str(overlay)
            result["overlay_fingerprint"]=rev["cooked"]["sha256"]
        return result
    def transact(self, root, source, recipe, options, reimport=False):
        root=ordinary(root,True)
        require(not (self.store.is_relative_to(root) or root.is_relative_to(self.store)),
                "editor registry and source project must be separate trees")
        require(options.trusted_local_project or recipe["trust"]=="strict",
                "trusted route requires explicit --trusted-local-project")
        with lock(self.writer), Operation(self.base) as operation:
            before=self.read() if reimport else None
            if reimport:
                require(before["source"]==source and before["recipe"]==recipe,"recipe changed during reimport")
                self.payload(before)
            else:
                require(not self.record.exists(),"asset already exists; use reimport")
            src=project_path(root,source)
            initial=identity(src,MAX_SOURCE,checkpoint=operation.check)
            tools=tool_fingerprints(recipe,options,operation.check)
            if before and not options.force and not stale_reasons(root,before,active(before),tools,operation.check):
                operation.check()
                return {"status":"unchanged",**self.resolution(before)}
            with tempfile.TemporaryDirectory(prefix=".scene-import-",dir=self.base) as temp:
                stage=Path(temp)
                candidate,cooked,deps,receipt=convert(root,source,recipe,options,stage,operation,initial)
                require(tool_fingerprints(recipe,options,operation.check)==tools,
                        "tool changed during import")
                body={"source_identity":initial,"dependencies":deps,"tools":tools,"cooked":cooked,"receipt":receipt}
                revision={"id":hashlib.sha256(canonical(body)).hexdigest(),**body}
                record=before or {"schema":SCHEMA,"name":self.name,"asset_id":uuid.uuid4().hex,
                                  "source":source,"recipe":recipe,"generation":0,"active":"","revisions":[]}
                if revision["id"] not in {r["id"] for r in record["revisions"]}:
                    require(len(record["revisions"])<MAX_REVISIONS,"history limit; create new asset")
                    record["revisions"].append(revision)
                record["active"]=revision["id"]
                record["generation"]+=1
                validate_record(record,self.name)
                path=self.payload(record,revision,False)
                def commit():
                    # Final dependency check inside the cancellation/commit lock.
                    require(not stale_reasons(root,record,revision,checkpoint=operation.check),
                            "source/dependency changed before commit")
                    operation.check()
                    if path.exists():
                        require(identity(path,MAX_OBJECT)==cooked,"existing immutable object differs")
                    else:
                        # Same-filesystem exclusive hard link publishes a
                        # complete synced inode, not a partially copied file.
                        # Drop the stage alias before exposing it via record.
                        with candidate.open("r+b") as f:os.fsync(f.fileno())
                        os.link(candidate,path)
                        try:
                            candidate.unlink()
                            require(identity(path,MAX_OBJECT)==cooked,"published payload differs")
                            sync_dir(self.objects)
                        except BaseException:
                            path.unlink(missing_ok=True)
                            raise
                    atomic_json(self.record,record)
                operation.publish(commit)
                return {"status":"imported" if before is None else "reimported",**self.resolution(record,revision)}
    def rollback(self, revision):
        with lock(self.writer), lock(self.base/"publish.lock",True):
            record=self.read()
            selected=next((rev for rev in record["revisions"] if rev["id"]==revision),None)
            require(selected is not None,"unknown revision")
            path=self.payload(record,selected)
            if record["active"]!=revision:
                record["active"]=revision
                record["generation"]+=1
                atomic_json(self.record,record)
            return {"status":"rolled-back",**self.resolution(record,selected)}

def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__)
    add_verbose(parser)
    parser.add_argument("--store",type=Path,required=True,help="trusted editor registry outside project")
    sub=parser.add_subparsers(dest="command",required=True)
    for command in ("import","reimport","status","resolve","history","rollback","cancel"):
        p=sub.add_parser(command)
        p.add_argument("asset")
        if command in {"import","reimport","status"}:
            p.add_argument("--project-root",type=Path,required=True)
            for x in ("cache","blender","cook","player"):
                p.add_argument("--"+x,type=Path)
        if command in {"import","reimport"}:
            p.add_argument("--trusted-local-project",action="store_true")
            p.add_argument("--force",action="store_true")
        if command=="import":
            p.add_argument("--source",required=True,help="portable project-relative source path")
            p.add_argument("--strict-isolation",action="store_true")
            p.add_argument("--bake-step",type=float,help="bounded USD skeleton resampling step")
            p.add_argument("--native-skeleton",action="store_true",help="explicit editable USD rig to native character asset")
            p.add_argument("--bake-skeleton",action="store_true",help="explicit bounded USD skeletal animation to geometry cache")
            p.add_argument("--mode",choices=("static","animated"),default="static")
            p.add_argument("--allow-compressed",action="store_true")
            g=p.add_mutually_exclusive_group()
            g.add_argument("--time",type=float);g.add_argument("--all-samples",action="store_true")
        if command=="rollback":p.add_argument("revision")
    a=parser.parse_args(argv)
    log=configure("scene-asset-editor",a.verbose)
    log.debug("command=%s",a.command)
    try:
        if hasattr(a,"project_root"):
            root=ordinary(a.project_root,True)
            store=Path(os.path.abspath(a.store))
            require(not (store.is_relative_to(root) or root.is_relative_to(store)),
                    "editor registry and source project must be separate trees")
        registry=Registry(a.store,a.asset,create=a.command=="import")
        if a.command=="import":
            kind=FORMATS.get(Path(a.source).suffix.lower())
            require(kind is not None,"unsupported source extension")
            relative(a.source)
            require(kind=="usd" or (a.time is None and not a.all_samples and not a.bake_skeleton and not a.native_skeleton and a.bake_step is None),"USD time and skeleton options require USD")
            require(kind=="blend" or (a.mode=="static" and not a.allow_compressed),"Blend options require Blend")
            recipe={"format":kind,"trust":"strict" if a.strict_isolation else "trusted-local",
                    "mode":a.mode,"allow_compressed":a.allow_compressed,"time":a.time,"all_samples":a.all_samples}
            if a.native_skeleton:
                require(a.all_samples and not a.bake_skeleton and a.bake_step is None,"native USD rig requires --all-samples, mutually exclusive with bake")
                recipe["native_skeleton"]=True
            if a.bake_skeleton:recipe["bake_skeleton"]=True
            if a.bake_step is not None:
                require(a.bake_skeleton and a.all_samples and math.isfinite(a.bake_step) and 0<a.bake_step<=1e9,"invalid skeletal resampling option")
                recipe["bake_step"]=a.bake_step
            result=registry.transact(a.project_root,a.source,recipe,a)
        elif a.command=="reimport":
            r=registry.read()
            result=registry.transact(a.project_root,r["source"],r["recipe"],a,True)
        elif a.command=="status":
            r=registry.read();rev=active(r);root=ordinary(a.project_root,True)
            tools=tool_fingerprints(r["recipe"],a) if any(getattr(a,k) for k in ("cache","blender","cook","player")) else None
            reasons=stale_reasons(root,r,rev,tools)
            try: registry.payload(r)
            except (OSError,Refused):reasons.append("cooked-missing-or-corrupt")
            result={"status":"stale" if reasons else "current","asset_id":r["asset_id"],"revision":rev["id"],
                    "generation":r["generation"],"reasons":reasons,"tools_checked":tools is not None}
        elif a.command=="resolve":
            r=registry.read();result={"status":"ok",**registry.resolution(r)}
        elif a.command=="history":result=registry.read()
        elif a.command=="rollback":result=registry.rollback(a.revision)
        else:result=cancel(registry.base)
        print(canonical(result).decode("ascii").strip())
        return Exit.OK
    except Cancelled as exc:
        log.info("cancelled: %s",exc)
        print(canonical({"status":"cancelled","message":str(exc)}).decode().strip())
        return Exit.CANCELLED
    except (Refused,OSError,ValueError,TypeError,KeyError,subprocess.SubprocessError) as exc:
        log.error("refused: %s",exc)
        log.debug("refusal details",exc_info=True)
        print(canonical({"status":"refused","message":str(exc)}).decode().strip())
        return Exit.INVALID

if __name__=="__main__":
    raise SystemExit(main())
