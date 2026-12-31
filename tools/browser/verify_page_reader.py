#!/usr/bin/env python3
"""Compile and execute the real cooperative BSX reader on single-threaded WASM."""
import argparse
from pathlib import Path
import subprocess

from build_wasm import COMMON_SOURCES, ROOT, compiler

# Same first-party sources as the preview, without graphics backends/renderer.
SOURCES = tuple(p for p in COMMON_SOURCES if
    p.startswith("engine/black_mesh_") and
    Path(p).stem in {
        "black_mesh_asset", "black_mesh_clusters", "black_mesh_geometric_error",
        "black_mesh_gpu_lod", "black_mesh_hierarchy", "black_mesh_lod_selection",
        "black_mesh_lod_transition", "black_mesh_page_reader", "black_mesh_page_residency",
        "black_mesh_parent_representation", "black_mesh_recursive_spatial_lod",
        "black_mesh_simplification", "black_mesh_spatial_lod", "black_mesh_streaming_runtime"
    }) + ("engine/black_math.cpp", "engine/scene.cpp", "engine/bsx_asset.cpp", "engine/geometry_validation.cpp",
          "tests/black_mesh_page_reader_tests.cpp")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--emsdk", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    artifact = out / "black_page_reader_test.js"
    # Match the preview's exception-catching contract. The allocation
    # regression must exercise the real catch/rollback rather than abort.
    command = [compiler(args.emsdk), "-std=c++23", "-O1", "-fexceptions", "-DBLACK_PLATFORM_WASM",
               "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
               "-I", str(ROOT / "engine"), "-sENVIRONMENT=node", "-sALLOW_MEMORY_GROWTH=1",
               *[str(ROOT / s) for s in SOURCES], "-o", str(artifact)]
    subprocess.run(command, cwd=ROOT, check=True)
    subprocess.run(["node", str(artifact)], cwd=ROOT, check=True, timeout=60)


if __name__ == "__main__":
    main()
