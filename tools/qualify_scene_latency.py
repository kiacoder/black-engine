#!/usr/bin/env python3
"""Measure cooked cache and character latency with native frame instrumentation.
No captures or artificial sleep; explicitly distinguish CPU call wall times
from asynchronous GPU timestamps. This is not a displayed FPS benchmark.
"""
from pathlib import Path
import argparse
from cli_diagnostics import parse_cli, report_error, get_logger
import hashlib
import json
import math
import platform
import re
import subprocess
import sys

def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()

def validate_log(out, marker, metrics, frames, gpu=False):
    if marker not in out:
        raise ValueError(f"Missing success marker: {marker}")
    patterns = re.findall(r"^TIMING (\w+) count=(\d+)(?: p50_ms=([\d.]+) p99_ms=([\d.]+) max_ms=([\d.]+))?$",out,re.M)
    if len(patterns)!=len(metrics) or {x[0] for x in patterns}!=set(metrics):
        raise ValueError("Missing or duplicate timing metric")
    result={}
    for name,n,p50,p99,maximum in patterns:
        n=int(n)
        if name=="gpu_timestamp":
            if not gpu or n!=frames:raise ValueError("Insufficient unique GPU timestamp coverage")
        elif n!=frames:raise ValueError("Incorrect CPU sample count")
        values=list(map(float,(p50,p99,maximum)))
        if not (0<=values[0]<=values[1]<=values[2] and all(math.isfinite(x) for x in values)):
            raise ValueError("Invalid percentile ordering")
        result[name]={"count":n,"p50_ms":values[0],"p99_ms":values[1],"max_ms":values[2]}
    if gpu:
        match=re.search(r"gpu_samples=(\d+) measured_serials=(\d+)",out)
        if not match or int(match[1])!=result["gpu_timestamp"]["count"] or int(match[2])!=frames:
            raise ValueError("GPU timestamp accounting mismatch")
    return result

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("runtime",type=Path)
    parser.add_argument("assets",type=Path)
    parser.add_argument("output",type=Path)
    parser.add_argument("--frames",type=int,default=180)
    a=parse_cli(parser,"scene-latency")
    if not 100<=a.frames<=2000:parser.error("frames must be 100..2000")
    runtime=a.runtime.resolve(strict=True);assets=a.assets.resolve(strict=True)
    a.output=a.output.resolve()
    a.output.mkdir(parents=True,exist_ok=False)
    windows=sys.platform=="win32";ext=".exe" if windows else ""
    cases=[]
    cache_names=("alembic-visibility-sdk","warehouse-usd","warehouse-alembic")
    char_names=("blender-shape-rig","usd-mixed-indexed","warehouse-blender")
    names=[n+".bgcache" for n in cache_names]+[n+".bchar" for n in char_names]
    before={n:digest(assets/n) for n in names}
    def invoke(case,exe,flags,marker="",metrics=(),gpu=False,expected=0):
        binary=runtime/(exe+ext)
        proc=subprocess.run([str(binary),*map(str,flags)],cwd=a.output,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,errors="replace",timeout=300)
        (a.output/(case+".log")).write_text(proc.stdout,encoding="utf-8")
        if proc.returncode!=expected:raise RuntimeError(f"{case}: exit {proc.returncode}, expected {expected}\n{proc.stdout}")
        data=validate_log(proc.stdout,marker,metrics,a.frames,gpu) if metrics else {}
        cases.append({"case":case,"exit":proc.returncode,"metrics":data})
        get_logger("scene-latency").debug("%s %s",case,data)
    for n in cache_names:
        for stream in (False,True):
            invoke("cpu-cache-"+n+("-stream" if stream else "-eager"),"black_geometry_cache",
                   ["benchmark",assets/(n+".bgcache"),a.frames,*(["--stream"] if stream else [])],
                   "CACHE_BENCHMARK PASS",("cpu_sample",))
        if windows:
            for backend in ("vulkan","d3d12"):
                invoke(backend+"-cache-"+n,"black_geometry_cache_preview",
                       [assets/(n+".bgcache"),"--"+backend,"--stream","--benchmark",a.frames],
                       "NATIVE_CACHE_BENCHMARK PASS",("cpu_stage","cpu_render_call","cpu_total","gpu_timestamp"),True)
    for n in char_names:
        invoke("cpu-character-"+n,"black_character_player",[assets/(n+".bchar"),"--profile-frames",a.frames],
               "CHARACTER_PROFILE PASS",("cpu_deform",))
        if windows:
            for backend in ("vulkan","d3d12"):
                for mode in ("cpu-skin","gpu-skin"):
                    invoke(backend+"-"+mode+"-"+n,"black_skin_preview",
                           ["--asset",assets/(n+".bchar"),"--"+backend,"--"+mode,"--pbr","--profile-frames",a.frames],
                           "NATIVE_CHARACTER_PROFILE PASS",("cpu_pose","cpu_draw","cpu_total","gpu_timestamp"),True)
    invoke("bad-cache-count","black_geometry_cache",["benchmark",assets/(cache_names[0]+".bgcache"),99],expected=2)
    invoke("bad-character-count","black_character_player",[assets/(char_names[0]+".bchar"),"--profile-frames","2001"],expected=2)
    if windows:
        invoke("conflicting-cache-mode","black_geometry_cache_preview",[assets/(cache_names[0]+".bgcache"),"--benchmark",a.frames,"--verify",a.output/"no-capture"],expected=2)
        invoke("missing-character-pbr","black_skin_preview",["--asset",assets/(char_names[0]+".bchar"),"--profile-frames",a.frames],expected=2)
        if (a.output/"no-capture").exists():raise RuntimeError("Conflicting mode created output")
    if before!={n:digest(assets/n) for n in names}:raise RuntimeError("Asset changed during measurement")
    receipt={"platform":platform.system(),"machine":platform.machine(),"frames":a.frames,"warmup":30,
             "asset_sha256":before,"cases":cases}
    (a.output/"results.json").write_text(json.dumps(receipt,indent=2)+"\n",encoding="utf-8")
    print(f"{len(cases)}/{len(cases)} PASS")
if __name__=="__main__":
    try:
        main()
    except (OSError,RuntimeError,ValueError,KeyError,subprocess.SubprocessError) as exc:
        report_error("scene-latency","qualification failed",exc)
        raise SystemExit(1)
