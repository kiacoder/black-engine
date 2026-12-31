#!/usr/bin/env python3
"""Build Black Engine's three first-party browser targets with Emscripten.

The native renderer shares Horizon, mesh and skin implementations. Keep the
source manifest common to all targets: each executable adds only its own RHI.
No external graphics runtime or Dawn port is linked.
"""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
# Full renderer source dependency closure. Keep synchronized with the native
# libraries in CMakeLists.txt. A link is a required part of every browser build.
COMMON_SOURCES = (
    'apps/wasm/wasm_main.cpp',
    'engine/black_math.cpp',
    'engine/camera.cpp',
    'engine/scene.cpp',
    'engine/bsx_asset.cpp',
    'engine/geometry_validation.cpp',
    'engine/renderer.cpp',
    'engine/render_material_upload.cpp',
    'engine/frame_graph.cpp',
    'engine/skin_deform.cpp',
    'engine/rhi/rhi_capabilities.cpp',
    'engine/rhi/rhi_device.cpp',
    'engine/black_horizon.cpp',
    'engine/black_horizon_atmosphere.cpp',
    'engine/black_horizon_clustered_lighting.cpp',
    'engine/black_horizon_environment_asset.cpp',
    'engine/black_horizon_gi_probes.cpp',
    'engine/black_horizon_gi_reference.cpp',
    'engine/black_horizon_gi_scene.cpp',
    'engine/black_horizon_local_shadow.cpp',
    'engine/black_horizon_normal.cpp',
    'engine/black_horizon_rgbe.cpp',
    'engine/black_horizon_shadow_pages.cpp',
    'engine/black_horizon_textured_pbr.cpp',
    'engine/black_horizon_weather_composition.cpp',
    'engine/black_horizon_weather_environment.cpp',
    'engine/black_horizon_weather_graph.cpp',
    'engine/black_mesh_asset.cpp',
    'engine/black_mesh_clusters.cpp',
    'engine/black_mesh_culling.cpp',
    'engine/black_mesh_geometric_error.cpp',
    'engine/black_mesh_gpu_lod.cpp',
    'engine/black_mesh_gpu_page_cache.cpp',
    'engine/black_mesh_hierarchy.cpp',
    'engine/black_mesh_hzb.cpp',
    'engine/black_mesh_hzb_gpu.cpp',
    'engine/black_mesh_lod_hierarchy.cpp',
    'engine/black_mesh_lod_runtime.cpp',
    'engine/black_mesh_lod_selection.cpp',
    'engine/black_mesh_lod_transition.cpp',
    'engine/black_mesh_page_reader.cpp',
    'engine/black_mesh_page_residency.cpp',
    'engine/black_mesh_page_skin.cpp',
    'engine/black_mesh_parent_representation.cpp',
    'engine/black_mesh_recursive_spatial_lod.cpp',
    'engine/black_mesh_simplification.cpp',
    'engine/black_mesh_spatial_lod.cpp',
    'engine/black_mesh_streaming_runtime.cpp',
    'engine/black_mesh_virtual_geometry_runtime.cpp',
)
TARGETS = {
    "webgl2": ("BLACK_RHI_WEBGL_ONLY", "rhi_webgl.cpp", "wasm", "black_engine.js", "harness.html", 2),
    "webgl1": ("BLACK_RHI_WEBGL1_ONLY", "rhi_webgl1.cpp", "wasm-webgl1", "black_engine_webgl1.js", "harness_webgl1.html", 1),
    "webgpu": ("BLACK_RHI_WEBGPU_ONLY", "rhi_webgpu.cpp", "wasm-webgpu", "black_engine_webgpu.js", "harness_webgpu.html", None),
}
BASE_EXPORTS = ["BE_Init", "BE_Frame", "BE_Resize", "BE_Key", "BE_Look", "BE_Status", "BE_BackendName", "BE_ReadPixel", "BE_CameraCoordinate"]


def compiler(emsdk: Path | None) -> str:
    # Older emsdk archives ship Windows launchers on POSIX too. Never
    # select a .bat/.exe on Unix merely because the file exists.
    names = ("em++.exe", "em++.bat") if os.name == "nt" else ("em++",)
    if emsdk is not None:
        base = emsdk.expanduser().resolve() / "upstream" / "emscripten"
        for name in names:
            candidate = base / name
            if candidate.is_file() and (os.name == "nt" or os.access(candidate, os.X_OK)):
                return str(candidate)
        raise SystemExit(f"em++ not found under {base}")
    for name in names:
        found = shutil.which(name)
        if found:
            return found
    raise SystemExit("em++ not on PATH; activate emsdk or pass --emsdk")


def syntax_failures(command: list[str], sources: list[str]) -> list[str]:
    """Collect all failed translation units after an actual build failure."""
    failures = []
    for source in sources:
        result = subprocess.run(command + ["-fsyntax-only", source],
                                cwd=ROOT, check=False)
        if result.returncode:
            failures.append(str(Path(source).relative_to(ROOT)))
    return failures


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", choices=TARGETS)
    parser.add_argument("--emsdk", type=Path, default=Path(os.environ["EMSDK"]) if os.environ.get("EMSDK") else None)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--diagnose-compile", action="store_true",
                        help="After a failed build, check every translation unit to collect compatibility diagnostics")
    args = parser.parse_args()
    define, backend, folder, artifact, harness, version = TARGETS[args.target]
    out = args.out.resolve() if args.out else ROOT / "build" / folder
    out.mkdir(parents=True, exist_ok=True)
    exports = list(BASE_EXPORTS)
    # The engine's transactional C++ error paths use try/catch. Emscripten
    # otherwise disables exception catching by default. Use JS exception
    # emulation rather than requiring native Wasm EH from preview browsers.
    command = [compiler(args.emsdk), "-std=c++23", "-O2", "-fexceptions", "-DBLACK_PLATFORM_WASM", f"-D{define}", "-I", str(ROOT / "engine")]
    syntax_command = list(command)
    sources = [str(ROOT / p) for p in COMMON_SOURCES] + [str(ROOT / "engine/rhi" / backend)]
    if version is not None:
        command.extend((f"-sMIN_WEBGL_VERSION={version}", f"-sMAX_WEBGL_VERSION={version}"))
        exports.append("BE_GlError")
    else:
        command.extend(("--js-library", str(ROOT / "tools/browser/webgpu_shim.js")))
        exports.extend(("BE_LastError", "BE_DeviceError", "BE_WGPU_Startup", "BE_WGPU_GetLastError",
                        "BE_VerifyShaderRetirement", "BE_DrawCount", "BE_VerifyDrawPages",
                        "BE_VerifyShaderDiagnostics", "BE_VerifyShaderDiagnosticPoll", "BE_VerifyQueueSignalStart", "BE_VerifyQueueSignalPoll", "BE_VerifyQueueSignalRetired", "BE_WGPU_ShaderDiagnosticCount", "BE_WGPU_GetLastShaderDiagnostic", "BE_SetVerificationCapture", "BE_VerificationSnapshotCopies", "BE_WGPU_GetCanvasFormat"))
    command.extend(("-sWASM=1", "-sMODULARIZE=1", "-sEXPORT_NAME=createBlackEngine", "-sEXPORTED_FUNCTIONS=[" + ",".join("_" + x for x in exports) + "]", "-sEXPORTED_RUNTIME_METHODS=[UTF8ToString]", "-sALLOW_MEMORY_GROWTH=1", "-sENVIRONMENT=web"))
    command.extend(sources)
    command.extend(("-o", str(out / artifact)))
    try:
        subprocess.run(command, cwd=ROOT, check=True)
    except subprocess.CalledProcessError:
        if args.diagnose_compile:
            # One compile/link attempt can stop at the first incompatible
            # source. Report every failing source without weakening the build.
            failures = syntax_failures(syntax_command, sources)
            print("Additional syntax failures:", ", ".join(failures) or "none", flush=True)
        raise
    shutil.copyfile(ROOT / "tools/browser" / harness, out / "index.html")
    shutil.copyfile(ROOT / "tools/browser/browser_input.js", out / "browser_input.js")
    print(f"{args.target} WASM build complete: {out}")


if __name__ == "__main__":
    main()
