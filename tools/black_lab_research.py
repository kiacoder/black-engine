"""Research-grade *first slices* for ten Black-Lab ideas.

The evidence is from production FrameGraph/Black-Mesh/Horizon native tests and
real D3D12/Vulkan renderer readbacks. Each module records its precise coverage.
Not-yet-exported HDR/depth/ID buffers, GPU fault injection, or per-shader pixel
lineage are NOT presented as implemented features.
"""
from __future__ import annotations
import concurrent.futures
import hashlib
import json
import math
import os
from pathlib import Path
import random
import re
import shutil
import statistics
import subprocess
from typing import Any
from PIL import Image, ImageChops, ImageFilter, ImageStat

MODULES = ("race_hunter", "shader_tournament", "framegraph_chaos",
           "lod_judge", "photometric_accountant", "vram_endurance",
           "pixel_family", "atmosphere_explorer", "buffer_duel",
           "benchmark_scientist")

def research_executable(lab: Any, name: str, exe: Path) -> Path:
    config = "Debug" if exe.parent.name.lower() == "debug" else "Release"
    p = lab.ROOT/"build"/config/(name+".exe")
    if not p.is_file():
        raise lab.LabError(f"Missing {p}; build the associated CMake target")
    return p

def native_policy(lab: Any, name: str, dest: Path, exe: Path,
                  seed: int, cycles: int) -> dict:
    result=subprocess.run([str(research_executable(lab,"black_lab_research_native",exe)),
                           name,str(seed or 1),str(cycles)],
                          text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                          timeout=90,check=False)
    (dest/(name+".log")).write_text(result.stdout,encoding="utf-8",errors="replace")
    if result.returncode:
        raise lab.LabError(f"{name} production native policy failed: {result.stdout[-1200:]}")
    try:
        report=json.loads(result.stdout.strip().splitlines()[-1])
    except (ValueError, IndexError) as ex:
        raise lab.LabError(f"Malformed {name} native research telemetry: {ex}")
    lab.save_json(dest/(name+".json"),report)
    return report

def run_existing(lab: Any, name: str, dest: Path, exe: Path,
                 args: tuple[str,...] = ()) -> dict:
    native=research_executable(lab,name,exe)
    p=subprocess.run([str(native),*args],cwd=dest,text=True,
                     stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                     timeout=150,check=False)
    log=dest/(name+".log")
    log.write_text(p.stdout,encoding="utf-8",errors="replace")
    if p.returncode!=0:
        raise lab.LabError(f"{name} production regression failed (exit {p.returncode}); see {log}")
    return {"executable":str(native),"output":str(log),"returncode":p.returncode}

def capture(lab: Any, exe: Path, dest: Path, *, mode: str, backend: str,
            seed: int, frames: int, count: int = 0) -> dict:
    return lab.native_run(exe,dest,mode=mode,backend=backend,seed=seed,
                          frames=frames,count=count,timeout=180)

def load_rgb(path: Path):
    with Image.open(path) as img:
        return img.convert("RGB")

def frame_differences(lab: Any, files: list[str], dest: Path) -> list[dict]:
    return [lab.image_metrics(Path(a),Path(b),dest/f"delta-{i:03d}.png")
            for i,(a,b) in enumerate(zip(files,files[1:]))]

def small_edges(path: Path):
    with Image.open(path) as im:
        return im.convert("RGB").convert("L").filter(ImageFilter.FIND_EDGES)

def confidence_interval(values: list[float], *, seed: int, iterations: int=1000):
    if len(values)<4:raise ValueError("at least four samples required")
    rng=random.Random(seed)
    boot=[statistics.median(rng.choices(values,k=len(values))) for _ in range(iterations)]
    boot.sort()
    return [round(boot[int(.025*(iterations-1))],5),
            round(boot[int(.975*(iterations-1))],5)]

def balanced_ab_order(seed: int, repetitions: int) -> list[str]:
    if repetitions%2:raise ValueError("balanced A/B order needs an even run count")
    rng=random.Random(seed)
    pairs=[["A","B"],["B","A"]]*(repetitions//4)
    if repetitions%4:pairs.append(["A","B"])
    rng.shuffle(pairs)
    return [case for pair in pairs for case in pair]

def run(name: str, lab: Any, exe: Path, dest: Path, *, backend: str, seed: int) -> dict:
    dest.mkdir(parents=True,exist_ok=True)
    other="vulkan" if backend=="d3d12" else "d3d12"
    if name=="race_hunter":
        page=native_policy(lab,"residency",dest,exe,seed,5000)
        # Actual GPU resource uploads/retirement in scene churn, with
        # independently scheduled real graphics processes. This does not
        # inject hardware queue races or device loss.
        cases=[(backend,seed),(other,seed^0x2468ACE),(backend,seed)]
        with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
            futures=[pool.submit(capture,lab,exe,dest/f"run{i}",
                       mode="race",backend=api,seed=case_seed or 1,
                       frames=20,count=12)
                     for i,(api,case_seed) in enumerate(cases)]
            runs=[f.result() for f in futures]
        matched=runs[0]["sha256"]==runs[2]["sha256"]
        frame_monotonic=all(all(y["renderer_frame_serial"]>x["renderer_frame_serial"]
             for x,y in zip(r["records"],r["records"][1:])) for r in runs)
        return {"status":"PASS" if matched and frame_monotonic else "FAIL",
                "actual_gpu_frames":sum(len(r["records"]) for r in runs),
                "same_seed_replay_exact":matched,"frame_serials_monotonic":frame_monotonic,
                "page_stress":page,"scope":"seeded CPU page interleavings + concurrent real GPU scene churn; not GPU queue fault injection"}
    if name=="shader_tournament":
        candidates=[]
        explicit=os.environ.get("BLACK_ENGINE_FXC")
        if explicit:
            candidates.append(Path(explicit))
        else:
            onpath=shutil.which("fxc")
            if onpath:candidates.append(Path(onpath))
            sdk=os.environ.get("WindowsSdkDir")
            program=os.environ.get("ProgramFiles(x86)")
            if sdk:
                candidates.extend(sorted((Path(sdk)/"bin").glob("*/x64/fxc.exe"),reverse=True))
            if program:
                kits_root=Path(program)/"Windows Kits"/"10"/"bin"
                candidates.extend(sorted(kits_root.glob("*/x64/fxc.exe"),reverse=True))
        fxc=next((p for p in candidates if p.is_file()),None)
        if not fxc:raise lab.LabError("FXC not available; cannot execute shader compiler tournament")
        src=lab.ROOT/"engine"/"shaders"/"black_horizon_matrix_sources.h"
        contents=src.read_text(encoding="utf-8")
        match=re.search(r'kMatrixVertexHlsl\[\]\s*=\s*R"BH\((.*?)\)BH"',contents,re.S)
        if not match:raise lab.LabError("Production HLSL matrix shader source not found")
        shader=dest/"production_matrix.hlsl"; shader.write_text(match.group(1),encoding="utf-8")
        builds=[]
        for label,flag in (("debug","/Od"),("optimized","/O3")):
            out=dest/(label+".dxbc")
            command=[str(fxc),"/nologo","/T","vs_5_0","/E","VSMain",
                     flag,"/Fo",str(out),str(shader)]
            proc=subprocess.run(command,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                                text=True,timeout=30,check=False)
            (dest/(label+".compiler.log")).write_text(proc.stdout,encoding="utf-8",errors="replace")
            if proc.returncode or not out.exists() or out.stat().st_size<64:
                raise lab.LabError(f"Production HLSL {label} compilation failed: {proc.stdout[-800:]}")
            data=out.read_bytes()
            if not data.startswith(b"DXBC"):
                raise lab.LabError("FXC output missing expected DXBC container")
            builds.append({"flag":flag,"bytes":len(data),"sha256":hashlib.sha256(data).hexdigest()})
        lab.save_json(dest/"compiler_matrix.json",builds)
        # Actual renderer compilation/execution tested independently; these
        # two compiled blobs are not dynamically substituted into the engine.
        native=capture(lab,exe,dest/"gpu_smoke",mode="showcase",backend=backend,
                       seed=seed,frames=1)
        return {"status":"PASS","production_shader_compiled":True,
                "optimization_variants":builds,
                "real_gpu_capture_sha256":native["sha256"][0],
                "scope":"FXC HLSL -Od/-O3 compile+DXBC validation and actual GPU smoke; not independent GLSL compiler execution or CPU shader equivalence"}
    if name=="framegraph_chaos":
        graph=native_policy(lab,"framegraph",dest,exe,seed,1200)
        old=run_existing(lab,"frame_graph_tests",dest,exe)
        return {"status":"PASS","randomized_graphs":graph["valid_dags"],
                "invalid_graph_rejected":graph["rejected_invalid"],
                "production_regression":old,
                "scope":"real CPU FrameGraph compiler scheduling/alias proofs; not injected GPU queue barriers"}
    if name=="lod_judge":
        policy=run_existing(lab,"black_mesh_lod_selection_tests",dest,exe)
        gpu=run_existing(lab,"renderer_gpu_lod_atlas_tests",dest,exe,
                          ("vulkan",) if backend=="vulkan" else ())
        camera=capture(lab,exe,dest/"camera_path",mode="ghost",
                       backend=backend,seed=seed,frames=7)
        edge_changes=[]
        for a,b in zip(camera["captures"],camera["captures"][1:]):
            ea,eb=small_edges(Path(a)),small_edges(Path(b))
            edge_changes.append(round(ImageStat.Stat(ImageChops.difference(ea,eb)).mean[0],5))
        if not all(math.isfinite(x) for x in edge_changes):
            raise lab.LabError("Nonfinite edge temporal differences")
        lab.save_json(dest/"edge_temporal.json",edge_changes)
        return {"status":"PASS","policy":policy,"gpu_lod":gpu,
                "camera_edge_change":edge_changes,
                "scope":"actual Black-Mesh LOD GPU/policy regressions plus screen-edge temporal diagnostics; no per-cluster motion vectors or LOD pop threshold yet"}
    if name=="photometric_accountant":
        oracle=native_policy(lab,"photometry",dest,exe,seed,32)
        base=run_existing(lab,"black_horizon_atmosphere_tests",dest,exe)
        return {"status":"PASS","bounded_atmosphere_oracle":oracle,
                "production_physics_test":base,
                "scope":"real CPU spectral transmittance and atmosphere invariants; path-traced BRDF calibration remains future work"}
    if name=="vram_endurance":
        rows=[]
        for api in (backend,other):
            result=capture(lab,exe,dest/api,mode="endurance",backend=api,
                           seed=seed,frames=32,count=8)
            samples=result["records"]
            private=[x["cpu_private_bytes"] for x in samples]
            transient=[x["transient_texture_bytes"] for x in samples]
            peak_growth=max(private)-min(private)
            # Sustained huge private memory spikes indicate leaks / allocation
            # churn; cap is intentionally generous and must be calibrated.
            safe=all(x>0 for x in private) and peak_growth<=128*1024*1024
            rows.append({"backend":api,"frames":32,"private_peak_growth_bytes":peak_growth,
                         "max_reported_transient_texture_bytes":max(transient),
                         "passed_memory_guard":safe,
                         "dimensions":[list(load_rgb(Path(result["captures"][i])).size)
                                       for i in (0,4,8,12)]})
        lab.save_json(dest/"memory_cycles.json",rows)
        return {"status":"PASS" if all(x["passed_memory_guard"] for x in rows) else "FAIL",
                "runs":rows,
                "scope":"real Renderer resize + resource churn, measured CPU private memory and engine transient allocation; total physical VRAM not available"}
    if name=="pixel_family":
        run=capture(lab,exe,dest/"ablation",mode="pixel_family",backend=backend,
                    seed=seed,frames=2)
        first,second=map(Path,run["captures"])
        metric=lab.image_metrics(first,second,dest/"object_ablation_difference.png")
        before=load_rgb(first);after=load_rgb(second)
        diff=ImageChops.difference(before,after).convert("L")
        maxdiff=max(diff.getextrema())
        if maxdiff<5 or metric["changed_pixel_fraction"]<0.001:
            return {"status":"FAIL","metric":metric,"reason":"removing primary scene entity had no measurable visual impact"}
        # An actual causal intervention, not a fabricated shading breakdown.
        bins=diff.point(lambda v:255 if v>=12 else 0)
        bbox=bins.getbbox()
        lab.save_json(dest/"attribution.json",{"entity":"showcase.primary",
                       "intervention":"remove Scene EntityHandle after frame 0",
                       "bbox":bbox,"metric":metric})
        return {"status":"PASS","metric":metric,"affected_bbox":bbox,
                "scope":"real object-level differential-render attribution; per-pass/material/light/triangle lineage unavailable"}
    if name=="atmosphere_explorer":
        output={}
        for api in (backend,other):
            data=capture(lab,exe,dest/api,mode="atmosphere_state",
                         backend=api,seed=seed,frames=6)
            counters=[[x["atmosphere_transmittance_builds"],
                       x["atmosphere_multiple_builds"],
                       x["atmosphere_sky_builds"]] for x in data["records"]]
            expected=[[1,1,1],[1,1,1],[1,1,2],[1,1,2],[2,2,3],[2,2,3]]
            output[api]={"observed":counters,"expected":expected,
                         "pass":counters==expected}
        lab.save_json(dest/"atmosphere_revisions.json",output)
        return {"status":"PASS" if all(v["pass"] for v in output.values()) else "FAIL",
                "revisions":output,
                "scope":"real GPU LUT invalidation: steady, Sun edit, physics edit; not randomized exhaustive state-space exploration"}
    if name=="buffer_duel":
        a=capture(lab,exe,dest/"d3d12",mode="showcase",backend="d3d12",
                  seed=seed,frames=1)
        b=capture(lab,exe,dest/"vulkan",mode="showcase",backend="vulkan",
                  seed=seed,frames=1)
        first,second=Path(a["captures"][0]),Path(b["captures"][0])
        rgb=lab.image_metrics(first,second,dest/"rgb_difference.png")
        edge1,edge2=small_edges(first),small_edges(second)
        edges=ImageStat.Stat(ImageChops.difference(edge1,edge2)).mean[0]
        lum1=load_rgb(first).convert("L").point(lambda v:255 if v>=48 else 0)
        lum2=load_rgb(second).convert("L").point(lambda v:255 if v>=48 else 0)
        masks=ImageChops.difference(lum1,lum2)
        mask_values=masks.get_flattened_data() if hasattr(masks,'get_flattened_data') else masks.getdata()
        changed=sum(1 for value in mask_values if value)
        mask_fraction=changed/(lum1.width*lum1.height)
        within=rgb["mean_abs_channel"]<=2 and rgb["max_channel_diff"]<=32 and \
               rgb["changed_pixel_fraction"]<=.15 and edges<=4 and mask_fraction<=.04
        result={"rgb":rgb,"edge_mae":round(edges,5),
                "luminance_mask_disagreement":round(mask_fraction,8)}
        lab.save_json(dest/"signal_parity.json",result)
        return {"status":"PASS" if within else "FAIL",**result,
                "scope":"real per-pixel RGB, edge and thresholded-luminance backend parity; HDR/depth/normals/ID/HZB buffers are NOT exported"}
    if name=="benchmark_scientist":
        order=balanced_ab_order(seed,12)
        results={"A":[],"B":[]}
        schedule=[]
        for i,label in enumerate(order):
            count=12 if label=="A" else 96
            r=capture(lab,exe,dest/f"trial_{i:02d}_{label}",
                      mode="performance",backend=backend,
                      seed=seed,count=count,frames=6)
            cpu=[x["cpu_renderer_ns"]/1e6 for x in r["records"][1:]]
            if any((not math.isfinite(x)) or x<=0 for x in cpu):
                raise lab.LabError("invalid real Renderer timing sample")
            median=statistics.median(cpu)
            results[label].append(median)
            schedule.append({"trial":i,"case":label,"objects":count,
                             "cpu_render_median_ms":round(median,5)})
        rng=random.Random(seed)
        diffs=[]
        for _ in range(1500):
            aa=statistics.median(rng.choices(results["A"],k=len(results["A"])))
            bb=statistics.median(rng.choices(results["B"],k=len(results["B"])))
            diffs.append(bb-aa)
        diffs.sort()
        ci=[round(diffs[int(.025*(len(diffs)-1))],5),
            round(diffs[int(.975*(len(diffs)-1))],5)]
        summary={"schedule":schedule,"cpu_renderer_A_ms":round(statistics.median(results["A"]),5),
                 "cpu_renderer_B_ms":round(statistics.median(results["B"]),5),
                 "difference_B_minus_A_ci95_ms":ci,
                 "significant_slowdown":ci[0]>0,
                 "significant_speedup":ci[1]<0}
        lab.save_json(dest/"balanced_trials.json",summary)
        return {"status":"PASS",**summary,
                "scope":"seeded balanced A/B ordering and bootstrap confidence interval on real Renderer CPU timing; readback synchronization and temperature not controlled"}
    raise lab.LabError(f"Unknown research module: {name}")
