"""Black-Lab: real native renderer experiments, replay and visual QA.

Requires: Python 3.10+, Pillow; native black_lab_native target for GPU experiments.
All artifacts are written to an isolated output directory, never into golden baselines.
"""
from __future__ import annotations
import argparse
from datetime import datetime, timezone
import hashlib
import json
import math
import os
from pathlib import Path
import statistics
import struct
import subprocess
import sys
import time
from typing import Any

try:
    from PIL import Image, ImageChops, ImageOps, ImageStat
except ImportError:
    Image = ImageChops = ImageOps = ImageStat = None

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_OUTPUT = ROOT / "build" / "black_lab_runs"
CORE_MODULES = ("chaos", "bug_hunter", "ghost", "twin", "pixel", "performance",
                "disaster", "physics", "metamorphic", "replay", "mutation", "author")
if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0,str(Path(__file__).resolve().parent))
from cli_diagnostics import parse_cli, report_error, get_logger
from black_lab_research import MODULES as RESEARCH_MODULES, run as run_research
MODULES = CORE_MODULES + RESEARCH_MODULES

class LabError(RuntimeError):
    pass


class NativeRunError(LabError):
    """Structured process/protocol failure with evidence kept on the local disk."""
    def __init__(self, mode, backend, kind, code, manifest):
        super().__init__(f"Native {mode}/{backend} failed ({kind}, exit={code}); see {manifest}")
        self.failure_kind = kind
        self.manifest = manifest


def _capture_is_complete(path: Path) -> bool:
    """Check the exact 24-bit BMP format written by black_lab_native.cpp."""
    if path.is_symlink() or not path.is_file():
        return False
    with path.open("rb") as f:
        header = f.read(54)
    if len(header) != 54 or header[:2] != b"BM":
        return False
    size, offset = struct.unpack_from("<IxxxxI", header, 2)
    dib, width, height, planes, bits, compression, image_size = struct.unpack_from(
        "<IiiHHII", header, 14)
    if (offset, dib, planes, bits, compression) != (54, 40, 1, 24, 0) or width <= 0 or height <= 0:
        return False
    expected = ((width * 3 + 3) & ~3) * height
    return image_size == expected and size == 54 + expected == path.stat().st_size


def _native_records(log: str, mode: str, backend: str, frames: int):
    records, issues = [], []
    def invalid_constant(value):
        raise ValueError(f"nonfinite JSON value: {value}")
    def unique_object(pairs):
        obj={}
        for key,value in pairs:
            if key in obj:
                raise ValueError("duplicate JSON key")
            obj[key]=value
        return obj
    def finite_float(value):
        number=float(value)
        if not math.isfinite(number):
            raise ValueError("nonfinite JSON value")
        return number
    for line in log.splitlines():
        # This is the machine-readable native frame protocol, not arbitrary
        # JSON in a third-party diagnostic log.
        if line.lstrip().startswith('{"frame"'):
            try:
                record = json.loads(line, parse_constant=invalid_constant,
                                    parse_float=finite_float, object_pairs_hook=unique_object)
                if not isinstance(record, dict):
                    raise ValueError("not a frame object")
                records.append(record)
            except (ValueError, TypeError):
                issues.append("malformed_frame_record")
    if len(records) != frames:
        issues.append("frame_count")
    for pos, record in enumerate(records):
        if type(record.get("frame")) is not int or record["frame"] != pos:
            issues.append("frame_sequence")
        if (record.get("mode"), record.get("backend"), record.get("image")) != (
                mode, backend, f"capture-{pos}.bmp"):
            issues.append("frame_identity")
    serials = [record["renderer_frame_serial"] for record in records
               if "renderer_frame_serial" in record]
    if serials and (len(serials) != len(records) or
                    any(type(value) is not int or value < 0 for value in serials) or
                    any(a >= b for a,b in zip(serials,serials[1:]))):
        issues.append("frame_serial_sequence")
    if any(line.startswith("BLACK_LAB_FAIL ") for line in log.splitlines()):
        issues.append("native_failure_marker")
    return records, sorted(set(issues)), len(serials) == frames and not issues


def _text_from_child(value) -> str:
    if isinstance(value, bytes):
        return value.decode("utf-8", errors="replace")
    return value or ""


def utc_stamp() -> str:
    return datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")

def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()

def native_path(override: str | None = None) -> Path:
    if override:
        p = Path(override).resolve()
        if not p.is_file():
            raise LabError(f"Missing native harness: {p}")
        return p
    choices = [ROOT / "build" / "Release" / "black_lab_native.exe",
               ROOT / "build" / "Debug" / "black_lab_native.exe"]
    choices.extend(sorted(ROOT.glob("build_*/Release/black_lab_native.exe")))
    for path in choices:
        if path.is_file():
            return path
    raise LabError("Build the CMake target black_lab_native (Release or Debug) first")

def verify_executable(name: str, exe: Path | None = None) -> Path:
    choices = [exe] if exe else [
        ROOT / "build" / "Release" / (name + ".exe"),
        ROOT / "build" / "Debug" / (name + ".exe")]
    for p in choices:
        if p is not None and p.is_file():
            return p
    raise LabError(f"Missing native verification executable: {name}")

def save_json(path: Path, obj: Any) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(obj, indent=2, sort_keys=True) + "\n", encoding="utf-8")

def native_run(exe: Path, destination: Path, *, mode: str = "showcase",
               backend: str = "d3d12", seed: int = 12345,
               count: int = 0, frames: int = 1, reverse: bool = False,
               timeout: int = 90) -> dict[str, Any]:
    if type(frames) is not int or not 1 <= frames <= 120:
        raise LabError("Native frame count must be 1..120")
    destination = destination.resolve()
    destination.mkdir(parents=True, exist_ok=True)
    # A previous run's frames cannot prove this invocation rendered anything.
    # Refuse stale results rather than deleting or silently reusing artifacts.
    if any(destination.glob("capture-*.bmp")) or any(
            (destination / name).exists() for name in ("manifest.json", "native.log")):
        raise LabError("Native destination already contains capture evidence; use a fresh path")
    prefix = destination / "capture"
    cmd = [str(exe.resolve()), mode, backend, str(prefix), str(seed), str(count),
           str(frames), "1" if reverse else "0"]
    start = time.monotonic()
    failure = None
    try:
        result = subprocess.run(cmd, cwd=destination, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                timeout=timeout, check=False,
                                env={**os.environ, "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS":"1"})
        code, log = result.returncode, _text_from_child(result.stdout)
        if code != 0:
            failure = "native_exit"
    except subprocess.TimeoutExpired as exc:
        code = 124
        log = _text_from_child(exc.output) + f"\nTimed out after {timeout}s\n"
        failure = "timeout"
    except OSError as exc:
        code = None
        log = f"Native launch failed ({type(exc).__name__})\n"
        failure = "launch_failed"
    (destination / "native.log").write_text(log, encoding="utf-8", errors="replace")
    records, issues, serials_checked = _native_records(log, mode, backend, frames)
    captures, hashes = [], []
    for pos in range(frames):
        capture = destination / f"capture-{pos}.bmp"
        try:
            if not _capture_is_complete(capture):
                issues.append(f"capture_incomplete_{pos}")
                continue
            hashes.append(sha256(capture))
            captures.append(str(capture))
        except OSError:
            issues.append(f"capture_io_{pos}")
    if mode=="loss_recovery":
        markers=("BLACK_LAB_LOSS completed_fence_failure_observed",
                 "BLACK_LAB_LOSS recovered_same_renderer")
        lines=log.splitlines()
        positions=[[i for i,line in enumerate(lines) if line==marker] for marker in markers]
        if (frames!=2 or len(hashes)!=2 or not serials_checked or
                any(len(p)!=1 for p in positions) or
                (all(len(p)==1 for p in positions) and positions[0][0]>=positions[1][0])):
            issues.append("loss_recovery_protocol")
        elif hashes[0]!=hashes[1]:
            issues.append("loss_recovery_visual_mismatch")
    if failure is None and issues:
        failure = "capture_protocol"
    evidence = {"ok":failure is None, "returncode":code, "command":cmd,
                "mode":mode,"backend":backend,"seed":seed,"count":count,
                "frames":frames,"reverse":reverse,"duration_s":round(time.monotonic()-start,3),
                "records":records,"captures":captures,"sha256":hashes,
                "failure_kind":failure,"protocol_issues":sorted(set(issues)),
                "frame_serials_checked":serials_checked}
    manifest = destination / "manifest.json"
    save_json(manifest, evidence)
    if failure:
        raise NativeRunError(mode, backend, failure, code, manifest)
    return evidence


# Exact existing test markers from tests/rhi_d3d12_tests.cpp. This parser never
# runs the native test or pretends to validate an actual device-loss injection.
RHI_RECOVERY_MARKERS = (
    "D3D12 resize wait-failure/recovery: PASS",
    "D3D12 backend tests passed",
    "D3D12 device teardown begin",
    "D3D12 device teardown complete",
    "D3D12 hidden window cleanup begin",
    "D3D12 hidden window cleanup complete",
)


def review_rhi_log_text(log: str, returncode: int) -> dict[str, Any]:
    lines = [line.strip() for line in log.splitlines()]
    positions = {marker: [i + 1 for i, line in enumerate(lines) if line == marker]
                 for marker in RHI_RECOVERY_MARKERS}
    missing = [marker for marker, indexes in positions.items() if not indexes]
    duplicate = [marker for marker, indexes in positions.items() if len(indexes) > 1]
    ordered = not missing and not duplicate and list(
        x[0] for x in positions.values()) == sorted(x[0] for x in positions.values())
    failure_count = sum(line.startswith("FAIL:") or
                        line in ("D3D12 resize wait-failure/recovery: FAIL","D3D12 backend tests FAILED")
                        for line in lines)
    skipped = returncode == 77 or any(line.startswith("note: D3D12 backend unavailable")
                                     and line.endswith("backend suite skipped") for line in lines)
    if returncode == 124 or skipped:
        status = "INCOMPLETE"
    elif returncode != 0 or failure_count:
        status = "FAIL"
    elif not ordered:
        status = "INCOMPLETE"
    else:
        status = "PASS"
    return {"status":status,"reported_returncode":returncode,"markers":positions,
            "missing":missing,"duplicate":duplicate,"ordered":ordered,
            "failure_count":failure_count,"skipped":skipped,
            "scope":"offline text receipt for existing D3D12 simulated wait-failure/teardown test; not proof of log provenance, real device loss or GPU race coverage"}


def review_rhi_log(path: Path, returncode: int) -> dict[str, Any]:
    # Only a caller-selected local log; do not dump its contents to stdout.
    with path.open("rb") as f:
        contents = f.read(2*1024*1024 + 1)
    if len(contents) > 2*1024*1024:
        raise LabError("RHI log exceeds the 2 MiB receipt limit")
    report = review_rhi_log_text(contents.decode("utf-8", errors="replace"), returncode)
    report["log_sha256"] = hashlib.sha256(contents).hexdigest()
    return report


def image_metrics(first: Path, second: Path, difference: Path | None = None) -> dict[str, float | int]:
    if Image is None:
        raise LabError("Pillow required for visual analysis; install 'Pillow'")
    with Image.open(first) as raw_a, Image.open(second) as raw_b:
        a, b = raw_a.convert("RGB"), raw_b.convert("RGB")
        if a.size != b.size:
            raise LabError(f"Image dimensions differ: {a.size} vs {b.size}")
        diff = ImageChops.difference(a,b)
        extrema = diff.getextrema()
        means = ImageStat.Stat(diff).mean
        total = a.width * a.height
        # number of pixels where any RGB component changed (not per-channel pixels)
        pixel_values = diff.get_flattened_data() if hasattr(diff, 'get_flattened_data') else diff.getdata()
        changed = sum(1 for px in pixel_values if px != (0,0,0))
        if difference:
            difference.parent.mkdir(parents=True, exist_ok=True)
            diff.point(lambda x: min(255, int(x)*4)).save(difference)
        return {"width":a.width,"height":a.height,
                "mean_abs_channel":round(sum(means)/3,6),
                "max_channel_diff":max(e[1] for e in extrema),
                "changed_pixel_fraction":round(changed/total,8),
                "exact_match":changed==0}

def inspect_pixel(image: Path, x: int | None = None, y: int | None = None) -> dict[str, Any]:
    if Image is None:
        raise LabError("Pillow required for pixel probes")
    with Image.open(image) as raw:
        rgb = raw.convert("RGB")
        w,h=rgb.size
        px,py=(w//2 if x is None else x),(h//2 if y is None else y)
        if not (0<=px<w and 0<=py<h):
            raise LabError("Pixel coordinates are outside the image")
        neighbors=[rgb.getpixel((xx,yy)) for yy in range(max(0,py-1),min(h,py+2))
                   for xx in range(max(0,px-1),min(w,px+2))]
        stats=ImageStat.Stat(rgb)
        return {"image":str(image),"position":[px,py],
                "rgb":list(rgb.getpixel((px,py))),
                "neighbor_min":list(map(min,zip(*neighbors))),
                "neighbor_max":list(map(max,zip(*neighbors))),
                "scene_channel_mean":[round(x,3) for x in stats.mean],
                "scene_channel_stddev":[round(x,3) for x in stats.stddev],
                "scope":"post-tonemap swapchain RGB; not a shader contribution trace"}

def module_run(module: str, exe: Path, dest: Path, *, backend: str,
               seed: int, physics_exe: Path | None = None) -> dict[str,Any]:
    dest.mkdir(parents=True,exist_ok=True)
    def native(tag: str, **kwargs: Any) -> dict[str, Any]:
        return native_run(exe,dest/tag,seed=seed,backend=backend,**kwargs)
    if module == "chaos":
        data=native("stress",mode="chaos",count=96,frames=5,timeout=180)
        return {"status":"PASS","scenes":1,"frames":5,"entity_count":data["records"][0]["scene_entities"],
                "evidence":str(dest/"stress"/"manifest.json")}
    if module == "bug_hunter":
        # Adaptive, reproducible adversarial search; minimize the object count if an error occurs.
        tries=[]
        failure=None
        for i, count in enumerate((0,12,48,120)):
            case_seed=(seed+i*7919)&0xffffffff or 1
            try:
                native_run(exe,dest/f"case_{i}",mode="chaos",backend=backend,
                           count=count,seed=case_seed,frames=2,timeout=120)
                tries.append({"seed":case_seed,"count":count,"pass":True})
            except LabError as err:
                failure=(case_seed,count,str(err));tries.append({"seed":case_seed,"count":count,"pass":False})
                break
        if failure:
            bad_seed,bad_count,message=failure
            low,high=0,bad_count
            while low<high:
                mid=(low+high)//2
                try:
                    native_run(exe,dest/f"minimize_{mid}",mode="chaos",backend=backend,
                               count=mid,seed=bad_seed,frames=2,timeout=120)
                    low=mid+1
                except LabError:
                    high=mid
            save_json(dest/"failure.json",{"seed":bad_seed,"minimum_failing_count":low,"trials":tries})
            return {"status":"FAIL","failure":message,"minimum_failing_count":low,"trials":tries}
        return {"status":"PASS","trials":tries,"note":"No failure detected in bounded search; not proof of absence"}
    if module == "ghost":
        data=native("camera_path",mode="ghost",frames=7,count=0)
        first=Path(data["captures"][0]); last=Path(data["captures"][-1])
        metric=image_metrics(first,last,dest/"path_difference.png")
        return {"status":"PASS" if metric["changed_pixel_fraction"]>=0.02 else "FAIL",
                "frames":7,"movement_metric":metric,
                "evidence":str(dest/"camera_path"/"manifest.json")}
    if module == "twin":
        a=native_run(exe,dest/"d3d12",backend="d3d12",seed=seed,mode="showcase")
        b=native_run(exe,dest/"vulkan",backend="vulkan",seed=seed,mode="showcase")
        reference,candidate=Path(a["captures"][0]),Path(b["captures"][0])
        metric=image_metrics(reference,candidate,dest/"backend_difference.png")
        # Diagnose orientation without silently normalizing or hiding a failure.
        inverted_path=dest/"vulkan_vertically_flipped_diagnostic.png"
        with Image.open(candidate) as captured:
            ImageOps.flip(captured.convert("RGB")).save(inverted_path)
        flipped=image_metrics(reference,inverted_path,dest/"flipped_difference.png")
        inversion_likely=(flipped["mean_abs_channel"]<1 and
                          metric["mean_abs_channel"]>flipped["mean_abs_channel"]*20)
        # The raw cross-API framebuffer must agree without any vertical flip;
        # permit small shader/driver quantization differences, but not broad
        # image changes or a wrong camera orientation.
        within_tolerance=(metric["mean_abs_channel"]<=2.0 and
                          metric["max_channel_diff"]<=32 and
                          metric["changed_pixel_fraction"]<=0.15)
        return {"status":"PASS" if within_tolerance else "FAIL",
                "comparison":metric,"vertical_flip_diagnostic":flipped,
                "suspected_vertical_orientation_mismatch":inversion_likely,
                "tolerances":{"mean_abs_channel":2.0,"max_channel_diff":32,
                              "changed_pixel_fraction":0.15},
                "note":"Raw swapchain images must share top-left orientation; flipped diagnostic is never accepted as a substitute"}
    if module == "pixel":
        data=native("pixel_probe",mode="showcase")
        probe=inspect_pixel(Path(data["captures"][0]))
        save_json(dest/"pixel_probe.json",probe)
        return {"status":"PASS","probe":probe}
    if module == "performance":
        runs={}
        for count in (0,32,96):
            result=native(f"objects_{count}",mode="performance",count=count,frames=8,timeout=180)
            samples=result["records"][1:]
            runs[str(count)]={"median_cpu_render_ms":round(statistics.median(
                    x["cpu_renderer_ns"]/1e6 for x in samples),4),
                "median_wall_ms":round(statistics.median(x["cpu_wall_us"]/1e3 for x in samples),4),
                "median_reported_gpu_ms":round(statistics.median(
                    x["gpu_ns"]/1e6 for x in samples),4),
                "scene_entities":samples[0]["scene_entities"]}
        save_json(dest/"performance.json",runs)
        return {"status":"PASS","runs":runs,"note":"Diagnostic timing; not a controlled performance claim"}
    if module == "disaster":
        data=native("malformed_mesh",mode="disaster",count=0,frames=1)
        log=(dest/"malformed_mesh"/"native.log").read_text(encoding="utf-8")
        if "BLACK_LAB_DISASTER malformed mesh rejected" not in log:
            raise LabError("Fault-injection rejection was not executed")
        return {"status":"PASS","recovery_capture":data["captures"][0],
                "scope":"invalid indexed mesh rejected and renderer continues"}
    if module == "physics":
        executable=physics_exe or verify_executable("renderer_hdr_scene_verify")
        argv=[str(executable)]+(["vulkan-hdr"] if backend=="vulkan" else [])
        try:
            result=subprocess.run(argv,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                                  cwd=dest,timeout=180,env={**os.environ,"BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS":"1"})
        except subprocess.TimeoutExpired as exc:
            raise LabError(f"CPU/GPU HDR physical oracle timed out: {exc}")
        (dest/"physics.log").write_text(result.stdout,encoding="utf-8",errors="replace")
        if result.returncode:
            raise LabError(f"Native HDR CPU/GPU oracle failed: exit {result.returncode}")
        if "H3 Renderer" not in result.stdout:
            raise LabError("Expected atmosphere CPU/GPU reference output is missing")
        return {"status":"PASS","real_oracle":True,"evidence":str(dest/"physics.log")}
    if module == "metamorphic":
        first=native_run(exe,dest/"ordered",mode="metamorphic",backend=backend,
                         seed=seed,count=20)
        second=native_run(exe,dest/"permuted",mode="metamorphic",backend=backend,
                          seed=seed,count=20,reverse=True)
        metric=image_metrics(Path(first["captures"][0]),Path(second["captures"][0]),
                             dest/"permutation_difference.png")
        return {"status":"PASS" if metric["exact_match"] else "FAIL",
                "comparison":metric,"invariant":"opaque scene image unchanged by draw insertion order",
                "tolerance":"exact pixel equality"}
    if module == "replay":
        first=native_run(exe,dest/"first",mode="replay",backend=backend,seed=seed,count=12,frames=3)
        second=native_run(exe,dest/"second",mode="replay",backend=backend,seed=seed,count=12,frames=3)
        differences=[image_metrics(Path(a),Path(b),dest/f"replay_diff_{i}.png")
                     for i,(a,b) in enumerate(zip(first["captures"],second["captures"]))]
        exact=all(d["exact_match"] for d in differences)
        return {"status":"PASS" if exact else "FAIL","all_frames_bitwise_identical":exact,
                "differences":differences,"evidence":str(dest/"first"/"manifest.json")}
    if module == "mutation":
        first=native("real_capture",mode="showcase")
        original=Path(first["captures"][0]); mutated=dest/"mutant.bmp"
        with Image.open(original) as raw:
            rgb=raw.convert("RGB")
            x,y=rgb.width//2,rgb.height//2
            r,g,b=rgb.getpixel((x,y))
            rgb.putpixel((x,y),(255-r,255-g,255-b))
            rgb.save(mutated)
        diff=image_metrics(original,mutated,dest/"mutation_difference.png")
        if diff["exact_match"]:
            raise LabError("Image mutation escaped regression detector")
        return {"status":"PASS","mutation_detected":True,"difference":diff,
                "scope":"image-oracle mutation, NOT source-code mutation"}
    if module == "author":
        data=native("scene_api",mode="author")
        log=(dest/"scene_api"/"native.log").read_text(encoding="utf-8")
        if "BLACK_LAB_AUTHOR create-edit-remove verified" not in log:
            raise LabError("Headless authoring checks did not execute")
        return {"status":"PASS","capture":data["captures"][0],
                "scope":"real Scene API create/edit/remove; GUI interaction unavailable"}
    if module in RESEARCH_MODULES:
        return run_research(module,sys.modules[__name__],exe,dest,backend=backend,seed=seed)
    raise LabError(f"Unknown module: {module}")

def run_suite(args: argparse.Namespace) -> int:
    destination=Path(args.output or DEFAULT_OUTPUT/utc_stamp()).resolve()
    destination.mkdir(parents=True,exist_ok=True)
    if (destination/"summary.json").exists():
        raise LabError("Suite destination already contains a summary; use a fresh path")
    selection=(MODULES if args.modules=="all" else
               RESEARCH_MODULES if args.modules=="research" else
               CORE_MODULES if args.modules=="core" else
               tuple(args.modules.split(",")))
    if not selection or any(x not in MODULES for x in selection):
        raise LabError("Invalid module selection; choose: "+", ".join(MODULES))
    exe=native_path(args.exe)
    results={}
    log=get_logger("black-lab")
    for name in selection:
        log.info("%s: starting",name)
        begin=time.monotonic()
        try:
            payload=module_run(name,exe,destination/name,backend=args.backend,seed=args.seed,
                               physics_exe=Path(args.physics_exe) if args.physics_exe else None)
            status=payload.pop("status")
        except NativeRunError as exc:
            status="ERROR";payload={"error":str(exc),"failure_kind":exc.failure_kind,
                                    "manifest":str(exc.manifest)}
        except Exception as exc:
            status="ERROR";payload={"error":str(exc)}
        results[name]={"status":status,"duration_s":round(time.monotonic()-begin,3),**payload}
        save_json(destination/"summary.json",{"run_dir":str(destination),"modules":results,
            "generated_utc":datetime.now(timezone.utc).isoformat()})
        (log.info if status=="PASS" else log.error)("%s: %s",name,status)
    if getattr(args,"json",False):
        print(json.dumps({"report":str(destination/"summary.json"),"modules":results},indent=2))
    else:
        print(f"[BLACK-LAB] report: {destination/'summary.json'}")
    return 1 if any(x["status"]!="PASS" for x in results.values()) else 0

def replay_manifest(args: argparse.Namespace) -> int:
    manifest=Path(args.manifest).resolve()
    params=json.loads(manifest.read_text(encoding="utf-8"))
    if not params.get("ok"):
        raise LabError("Cannot replay incomplete manifest")
    # Explicitly validate recorded values; never execute an untrusted stored command.
    executable=native_path(args.exe)
    result=native_run(executable,Path(args.output or manifest.parent/"replay_verification"),
                      mode=params["mode"],backend=params["backend"],seed=int(params["seed"]),
                      count=int(params["count"]),frames=int(params["frames"]),
                      reverse=bool(params["reverse"]))
    match=result["sha256"]==params["sha256"]
    print(json.dumps({"replay_hash_match":match,"source":str(manifest),
                      "new_manifest":str(Path(args.output or manifest.parent/"replay_verification")/"manifest.json")},
                     indent=2))
    return 0 if match else 1

def inspect_gbuffer_pixel(directory: Path, width: int, height: int,
                          x: int, y: int) -> dict[str, Any]:
    """Read five real aligned planes from the standalone scene G-buffer capture.

    Coordinates use the stored row order; no inference of object, primitive,
    shader invocation or production HDR provenance is attempted.
    """
    if not (1 <= width <= 4096 and 1 <= height <= 4096 and
            0 <= x < width and 0 <= y < height):
        raise LabError("Invalid G-buffer dimensions or pixel coordinate")
    planes = (("material", "<4B"), ("normal_roughness", "<4e"),
              ("depth", "<f"), ("deferred", "<4B"), ("forward", "<4B"))
    samples, identities = {}, {}
    for i, (name, fmt) in enumerate(planes):
        path = directory / f"plane{i}.raw"
        stride = struct.calcsize(fmt)
        pitch = (width * stride + 255) & ~255
        size = pitch * height
        if not path.is_file() or path.is_symlink() or path.stat().st_size != size:
            raise LabError(f"Missing or incomplete G-buffer plane {i} (expected {size} bytes)")
        with path.open("rb") as stream:
            stream.seek(y * pitch + x * stride)
            data = stream.read(stride)
            if len(data) != stride:
                raise LabError(f"Incomplete G-buffer pixel in plane {i}")
        values = struct.unpack(fmt, data)
        if not all(math.isfinite(v) for v in values):
            raise LabError(f"Nonfinite G-buffer pixel in plane {i}")
        samples[name] = list(values)
        identities[name] = {"size": size, "row_pitch": pitch, "sha256": sha256(path)}
    depth = samples["depth"][0]
    normal = samples["normal_roughness"][:3]
    roughness = samples["normal_roughness"][3]
    if not 0 <= depth <= 1:
        raise LabError("G-buffer depth outside [0,1]")
    coverage = depth < 1
    norm = math.sqrt(sum(v*v for v in normal))
    if coverage and (abs(norm-1) >= .002 or not .0449 <= roughness <= 1):
        raise LabError("Covered G-buffer pixel has invalid normal or roughness")
    # Same simple standalone resolve used by inspect_scene_gbuffer.py, not
    # the production renderer lighting chain. Work from stored quantized data.
    def unit(v):
        length = math.sqrt(sum(a*a for a in v))
        return [a/length for a in v]
    if coverage:
        n = unit(normal)
        light, view = unit([-.4,.8,-.5]), unit([-.8,.2,-.3])
        half = unit([a+b for a,b in zip(light,view)])
        nl = max(0., sum(a*b for a,b in zip(n,light)))
        nh = max(0., sum(a*b for a,b in zip(n,half)))
        spec = nh ** (64*(1-roughness)+4*roughness) * nl
        metallic = samples["material"][3]/255
        base = [v/255 for v in samples["material"][:3]]
        cpu = [round(255*min(1.,max(0.,b*(.14+.68*nl)*(1-.65*metallic)
                       +(.04*(1-metallic)+b*metallic)*spec*.24))) for b in base]
    else:
        cpu = [0,0,0]
    deferred, forward = samples["deferred"][:3], samples["forward"][:3]
    cpu_error = max(abs(a-b) for a,b in zip(cpu,deferred))
    cross_error = max(abs(a-b) for a,b in zip(deferred,forward))
    equivalent = cpu_error <= 1 and cross_error <= 5 and (
        coverage or (deferred == [0,0,0] and forward == [0,0,0]))
    return {"status": "PASS" if equivalent else "FAIL",
            "scope": "standalone captured material/depth/resolve pixel, not production draw lineage",
            "coordinate": [x,y], "dimensions": [width,height], "covered": coverage,
            "samples": samples, "plane_identities": identities,
            "cpu_resolve_rgb": cpu, "cpu_max_error": cpu_error,
            "forward_max_error": cross_error,
            "unavailable": ["object_id","primitive_id","hdr_color","shader_invocation"]}


def inspect_hdr_pixel(hdr: Path, rgba: Path, width: int, height: int,
                      x: int, y: int) -> dict[str, Any]:
    """Review one paired native RGBA16F (pre-weather/tone map) / RGBA8 frame.

    Explicit sizes avoid relying on filename resolution or implicit padding.
    No tone-map equality is asserted: later passes can modify final color.
    """
    if not (1 <= width <= 4096 and 1 <= height <= 4096 and
            0 <= x < width and 0 <= y < height):
        raise LabError("Invalid HDR dimensions or pixel coordinate")
    pixels=width*height
    values={}
    identities={}
    for name,path,fmt in (("linear_hdr",hdr,"<4e"),("display_rgba",rgba,"<4B")):
        stride=struct.calcsize(fmt)
        size=pixels*stride
        if not path.is_file() or path.is_symlink() or path.stat().st_size != size:
            raise LabError(f"Missing or incomplete {name} frame (expected {size} bytes)")
        lo=[math.inf]*4
        hi=[-math.inf]*4
        selected=None
        digest=hashlib.sha256()
        i=0
        with path.open("rb") as stream:
            # One row at a time; hash and validate the same bytes used for stats.
            for row in range(height):
                data=stream.read(width*stride)
                if len(data)!=width*stride:
                    raise LabError(f"Incomplete {name} row")
                digest.update(data)
                if row==y:
                    selected=list(struct.unpack_from(fmt,data,x*stride))
                if name=="linear_hdr":
                    for sample in struct.iter_unpack(fmt,data):
                        if not all(math.isfinite(v) for v in sample):
                            raise LabError("Nonfinite linear HDR frame value")
                        for c,v in enumerate(sample):
                            lo[c]=min(lo[c],v)
                            hi[c]=max(hi[c],v)
                        i+=1
            if stream.read(1):
                raise LabError(f"Unexpected appended {name} frame data")
        values[name]=selected
        identities[name]={"size":size,"sha256":digest.hexdigest()}
        if name=="linear_hdr":
            assert i==pixels
            bounds={"min":lo,"max":hi,"finite_pixels":i}
    return {"status":"PASS","scope":"caller-paired saved pre-weather linear HDR and final RGBA8, not individual shader or draw lineage",
            "coordinate":[x,y],"dimensions":[width,height],"samples":values,
            "frame_identities":identities,"hdr_bounds":bounds,
            "unavailable":["object_id","primitive_id","pass_contributions"]}


def review_capture_archive(manifest: Path) -> dict[str, Any]:
    """Validate retained real frame evidence without ever replaying a command."""
    if not manifest.is_file() or manifest.is_symlink() or manifest.stat().st_size>4*1024*1024:
        raise LabError("Missing or oversized native manifest")
    def unique(pairs):
        obj={}
        for key,value in pairs:
            if key in obj:
                raise LabError("Duplicate archive JSON key")
            obj[key]=value
        return obj
    def reject_constant(value):
        raise LabError("Nonfinite archive JSON value")
    data=json.loads(manifest.read_text(encoding="utf-8"),object_pairs_hook=unique,
                    parse_constant=reject_constant)
    if not isinstance(data,dict):
        raise LabError("Native archive is not a manifest object")
    frames=data.get("frames")
    if (data.get("ok") is not True or type(data.get("returncode")) is not int or
            data["returncode"]!=0 or type(frames) is not int or not 1<=frames<=120 or
            type(data.get("seed")) is not int or not 1<=data["seed"]<=0xffffffff or
            type(data.get("count")) is not int or not 0<=data["count"]<=300 or
            type(data.get("reverse")) is not bool or
            data.get("backend") not in ("d3d12","vulkan") or
            not isinstance(data.get("mode"),str)):
        raise LabError("Incomplete native manifest identity")
    records=data.get("records")
    hashes=data.get("sha256")
    if (not isinstance(records,list) or len(records)!=frames or
            not all(isinstance(record,dict) and "frame" in record for record in records) or
            not isinstance(hashes,list) or len(hashes)!=frames):
        raise LabError("Incomplete frame records or hashes")
    # Use the same strict frame identity and serial oracle as native_run.
    coded="\n".join(json.dumps({"frame":r["frame"],**r},allow_nan=False) for r in records)
    parsed,issues,serials=_native_records(coded,data["mode"],data["backend"],frames)
    if issues or not serials or len(parsed)!=frames:
        raise LabError("Native archive frame protocol or serials invalid")
    expected={f"capture-{i}.bmp" for i in range(frames)}
    if {p.name for p in manifest.parent.glob("capture-*.bmp")}!=expected:
        raise LabError("Native archive capture membership mismatch")
    for i,expected_hash in enumerate(hashes):
        path=manifest.parent/f"capture-{i}.bmp"
        if not _capture_is_complete(path) or sha256(path)!=expected_hash:
            raise LabError(f"Native archive capture {i} does not match recorded hash")
    identity={k:data[k] for k in ("mode","backend","seed","count","frames","reverse")}
    return {"identity":identity,"records":parsed,"sha256":hashes,"frames_verified":frames}


def review_replay_archives(first: Path, second: Path) -> dict[str, Any]:
    a,b=review_capture_archive(first),review_capture_archive(second)
    if a["identity"]!=b["identity"]:
        raise LabError("Different capture parameters; replay comparison is invalid")
    differences=[i for i,(x,y) in enumerate(zip(a["sha256"],b["sha256"])) if x!=y]
    return {"status":"FAIL" if differences else "PASS","identity":a["identity"],
            "frames_verified":a["frames_verified"]+b["frames_verified"],
            "different_frames":differences,
            "scope":"archived same-parameter replay evidence, not hardware race injection"}


def review_ablation_pixel(manifest: Path, x: int, y: int) -> dict[str, Any]:
    data=review_capture_archive(manifest)
    a=data["records"]
    if (data["identity"]["mode"]!="pixel_family" or len(a)!=2 or
            type(a[0].get("scene_entities")) is not int or
            type(a[1].get("scene_entities")) is not int or
            a[0]["scene_entities"]!=a[1]["scene_entities"]+1):
        raise LabError("Archive is not the two-frame primary entity removal fixture")
    first,second=(manifest.parent/"capture-0.bmp",manifest.parent/"capture-1.bmp")
    before,after=inspect_pixel(first,x,y),inspect_pixel(second,x,y)
    metrics=image_metrics(first,second)
    changed=before["rgb"]!=after["rgb"]
    return {"status":"PASS" if metrics["changed_pixel_fraction"]>=.001 and
            metrics["max_channel_diff"]>=5 else "FAIL",
            "coordinate":[x,y],"before":before["rgb"],"after":after["rgb"],
            "selected_pixel_changed":changed,"scene_entities":[a[0]["scene_entities"],a[1]["scene_entities"]],
            "frames_verified":2,"image_metrics":metrics,
            "scope":"archived primary entity removal fixture; not a per-draw object-ID buffer"}


def review_lineage_fixture(prefix: Path, x: int, y: int) -> dict[str, Any]:
    """Full seven-plane, two-overlapping-object native fixture oracle."""
    w,h=257,145
    if not (0<=x<w and 0<=y<h):
        raise LabError("Lineage coordinate outside fixed fixture")
    formats=("<4B","<4e","<f","<4B","<4B","<4e","<f")
    planes=[]
    identities=[]
    for i,fmt in enumerate(formats):
        stride=struct.calcsize(fmt)
        pitch=(w*stride+255)&~255
        path=prefix.with_name(prefix.name+f"_{i}.raw")
        if not path.is_file() or path.is_symlink() or path.stat().st_size!=pitch*h:
            raise LabError(f"Missing or incomplete lineage plane {i}")
        data=path.read_bytes()
        if len(data)!=pitch*h:
            raise LabError(f"Incomplete lineage plane {i}")
        planes.append((fmt,stride,pitch,data))
        identities.append({"size":len(data),"row_pitch":pitch,"sha256":hashlib.sha256(data).hexdigest()})
    def at(px,py):
        return [struct.unpack_from(fmt,data,py*pitch+px*stride) for fmt,stride,pitch,data in planes]
    # Independent CPU point-in-triangle oracle. Ignore pixels within one
    # pixel of an edge to avoid differences in hardware top-left convention.
    triangles=(((-.8,-.8),(.8,-.8),(0,.8)),((-.1,-.8),(.95,-.8),(.9,.8)))
    def side(a,b,p):
        return (b[0]-a[0])*(p[1]-a[1])-(b[1]-a[1])*(p[0]-a[0])
    def cpu_id(px,py):
        pos=((px+.5)*2/w-1,(py+.5)*2/h-1)
        memberships=[]
        for tri in triangles:
            distances=[]
            for a,b in zip(tri,tri[1:]+tri[:1]):
                distances.append(side(a,b,pos)/math.hypot(b[0]-a[0],b[1]-a[1]))
            if any(abs(v)<2.0/min(w,h) for v in distances):
                return None
            memberships.append(all(v>0 for v in distances) or all(v<0 for v in distances))
        return 1 if memberships[0] else 2 if memberships[1] else 0
    colors=((0,0,0,0),(255,0,0,255),(0,255,0,255))
    counts=[0,0,0]
    spatial=0
    selected=None
    for py in range(h):
        for px in range(w):
            a,n,z,resolve,raw_id,hdr,id_depth=at(px,py)
            if raw_id not in colors:
                raise LabError(f"Invalid object ID at ({px},{py})")
            obj=colors.index(raw_id)
            counts[obj]+=1
            expected_depth=(1.,.25,.5)[obj]
            expected_albedo=colors[obj][:3]+(255,)
            expected_normal=(.5,.5,1.,.25) if obj else (0.,0.,0.,0.)
            expected_hdr=(4.,1.,.25,1.) if obj else (0.,0.,0.,0.)
            expected_resolve=tuple(round(c*(1-expected_depth)) for c in expected_albedo[:3])+(255,)
            if (a!=expected_albedo or n!=expected_normal or z!=(expected_depth,) or
                    id_depth!=z or hdr!=expected_hdr or
                    any(abs(a-b)>1 for a,b in zip(resolve,expected_resolve))):
                raise LabError(f"Material/HDR/depth lineage mismatch at ({px},{py})")
            expected_id=cpu_id(px,py)
            if expected_id is not None:
                spatial+=1
                if expected_id!=obj:
                    raise LabError(f"CPU raster identity mismatch at ({px},{py})")
            if (px,py)==(x,y):
                selected={"object_id":obj,"material_rgba":list(a),"normal_roughness_encoded":list(n),
                          "depth":z[0],"linear_hdr":list(hdr),"resolved_rgba":list(resolve),
                          "producing_passes":["geometry","diagnostic resolve","object-ID/HDR replay"]}
    if not all(counts) or spatial<w*h*.8:
        raise LabError("Lineage fixture did not cover both objects and background")
    return {"status":"PASS","dimensions":[w,h],"coordinate":[x,y],"pixel":selected,
            "object_pixel_counts":counts,"pixels_verified":w*h,"cpu_spatial_pixels":spatial,
            "plane_identities":identities,
            "scope":"two-object opaque Vulkan diagnostic fixture with CPU raster/material oracle; not arbitrary production draw lineage"}


# Fixed first-party bounded native probes; never execute commands stored
# in manifests or accept arbitrary fault/driver configuration.
QUEUE_HAZARD_CASES={
    "abort":("--abort-recovery-only","Vulkan offscreen abort recovery PASS"),
    "failed-submit":("--failed-submit-only","Vulkan failed-submit regression PASS"),
    "wsi-abort":("--wsi-abort-recovery-only","Vulkan WSI abort recovery PASS"),
    "begin":("--begin-recovery-phase-only","Vulkan begin recovery phase PASS"),
}


def queue_hazard_probe(case: str, exe: Path, destination: Path) -> dict[str, Any]:
    flag,marker=QUEUE_HAZARD_CASES[case]
    destination=destination.resolve()
    destination.mkdir(parents=True,exist_ok=True)
    log_path=destination/"native.log"
    receipt=destination/"manifest.json"
    if log_path.exists() or receipt.exists():
        raise LabError("Queue hazard destination already contains evidence")
    start=time.monotonic()
    try:
        # The existing native test selects a safe seam, before submission or
        # on completed fences. Only one small case, never concurrent stress.
        child=subprocess.run([str(exe.resolve()),flag],cwd=destination,
                stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=45,check=False,
                env={**os.environ,"BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS":"1"})
        code,log=child.returncode,_text_from_child(child.stdout)
    except subprocess.TimeoutExpired as exc:
        code,log=124,_text_from_child(exc.output)
    except OSError:
        code,log=None,"Native probe launch failed"
    log_path.write_text(log,encoding="utf-8",errors="replace")
    lines=[line.strip() for line in log.splitlines()]
    status=("INCOMPLETE" if code in (None,77,124) else
            "PASS" if code==0 and lines.count(marker)==1 and
            not any(line.startswith("FAIL:") for line in lines) else "FAIL")
    result={"status":status,"case":case,"returncode":code,
            "marker_count":lines.count(marker),"duration_s":round(time.monotonic()-start,3),
            "log_sha256":sha256(log_path),
            "scope":"native queue/encoder ordering and recovery diagnostic; no physical device fault or concurrent stress"}
    save_json(receipt,result)
    return result


def main() -> int:
    parser=argparse.ArgumentParser(description="Black-Lab native rendering quality experiments")
    commands=parser.add_subparsers(dest="command",required=True)
    suite=commands.add_parser("suite",help="Run one or all real test modules")
    suite.add_argument("--modules",default="all",help="Comma-separated names, core (12), research (10), or all (22)")
    suite.add_argument("--backend",choices=("d3d12","vulkan"),default="d3d12")
    suite.add_argument("--seed",type=int,default=12345)
    suite.add_argument("--exe")
    suite.add_argument("--physics-exe")
    suite.add_argument("--output")
    suite.add_argument("--json",action="store_true",help="emit suite result JSON on stdout")
    replay=commands.add_parser("replay",help="Replay native capture manifest and check SHA-256")
    replay.add_argument("manifest")
    replay.add_argument("--exe")
    replay.add_argument("--output")
    compare=commands.add_parser("compare",help="Compute visual regression metrics and difference image")
    compare.add_argument("reference")
    compare.add_argument("candidate")
    compare.add_argument("--difference")
    pixel=commands.add_parser("pixel",help="Inspect real captured RGB pixel and neighbors")
    pixel.add_argument("image")
    pixel.add_argument("--x",type=int)
    pixel.add_argument("--y",type=int)
    review=commands.add_parser("review-rhi-log",help="Review a saved D3D12 wait-failure/teardown test receipt; never run it")
    review.add_argument("log",type=Path)
    review.add_argument("--return-code",type=int,required=True,help="Observed native process exit code")
    gbuffer=commands.add_parser("gbuffer-pixel",help="Inspect a saved standalone G-buffer pixel without GPU execution")
    gbuffer.add_argument("directory",type=Path)
    for name in ("width","height","x","y"):
        gbuffer.add_argument("--"+name,type=int,required=True)
    hdr=commands.add_parser("hdr-pixel",help="Review a saved native linear HDR and display color frame without GPU execution")
    hdr.add_argument("hdr",type=Path)
    hdr.add_argument("rgba",type=Path)
    for name in ("width","height","x","y"):
        hdr.add_argument("--"+name,type=int,required=True)
    archive=commands.add_parser("review-replay",help="Verify two retained same-parameter frame archives without GPU execution")
    archive.add_argument("first",type=Path)
    archive.add_argument("second",type=Path)
    ablation=commands.add_parser("ablation-pixel",help="Inspect a retained primary entity removal fixture")
    ablation.add_argument("manifest",type=Path)
    ablation.add_argument("--x",type=int,required=True)
    ablation.add_argument("--y",type=int,required=True)
    loss=commands.add_parser("loss-recovery",help="Run two small frames with one completion-proven simulated device-loss report")
    loss.add_argument("--backend",choices=("d3d12","vulkan"),required=True)
    loss.add_argument("--exe")
    loss.add_argument("--output",type=Path,required=True)
    lineage=commands.add_parser("lineage-pixel",help="Verify all seven saved native fixture planes and inspect an object pixel")
    lineage.add_argument("prefix",type=Path)
    lineage.add_argument("--x",type=int,required=True)
    lineage.add_argument("--y",type=int,required=True)
    hazard=commands.add_parser("queue-hazard",help="Run one bounded native Vulkan ordering/recovery diagnostic")
    hazard.add_argument("--case",choices=tuple(QUEUE_HAZARD_CASES),required=True)
    hazard.add_argument("--exe",type=Path,required=True)
    hazard.add_argument("--output",type=Path,required=True)
    args=parse_cli(parser,"black-lab")
    if args.command=="queue-hazard":
        result=queue_hazard_probe(args.case,verify_executable("rhi_vulkan_tests",args.exe),args.output)
        print(json.dumps(result,indent=2))
        return {"PASS":0,"FAIL":1,"INCOMPLETE":2}[result["status"]]
    if args.command=="lineage-pixel":
        result=review_lineage_fixture(args.prefix,args.x,args.y)
        print(json.dumps(result,indent=2,allow_nan=False))
        return 0
    if args.command=="loss-recovery":
        result=native_run(native_path(args.exe),args.output,mode="loss_recovery",
                          backend=args.backend,frames=2,timeout=45)
        print(json.dumps({"status":"PASS","backend":args.backend,"frames":result["frames"],
                          "same_pixels":result["sha256"][0]==result["sha256"][1],
                          "scope":"simulated loss report after native completion and same-renderer recovery",
                          "manifest":str(args.output/"manifest.json")},indent=2))
        return 0
    if args.command=="suite":
        return run_suite(args)
    if args.command=="replay":
        return replay_manifest(args)
    if args.command=="compare":
        print(json.dumps(image_metrics(Path(args.reference),Path(args.candidate),
                                      Path(args.difference) if args.difference else None),indent=2))
    if args.command=="pixel":
        print(json.dumps(inspect_pixel(Path(args.image),args.x,args.y),indent=2))
    if args.command in ("review-replay","ablation-pixel"):
        result=(review_replay_archives(args.first,args.second) if args.command=="review-replay"
                else review_ablation_pixel(args.manifest,args.x,args.y))
        print(json.dumps(result,indent=2,allow_nan=False))
        return 0 if result["status"]=="PASS" else 1
    if args.command=="hdr-pixel":
        result=inspect_hdr_pixel(args.hdr,args.rgba,args.width,args.height,args.x,args.y)
        print(json.dumps(result,indent=2,allow_nan=False))
        return 0
    if args.command=="gbuffer-pixel":
        result=inspect_gbuffer_pixel(args.directory,args.width,args.height,args.x,args.y)
        print(json.dumps(result,indent=2,allow_nan=False))
        return 0 if result["status"]=="PASS" else 1
    if args.command=="review-rhi-log":
        result=review_rhi_log(args.log,args.return_code)
        print(json.dumps(result,indent=2))
        return {"PASS":0,"FAIL":1,"INCOMPLETE":2}[result["status"]]
    return 0

if __name__=="__main__":
    try:
        sys.exit(main())
    except (LabError,OSError,ValueError,KeyError) as exc:
        report_error("black-lab","command failed",exc)
        sys.exit(2)
