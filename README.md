# ⬛ Black Engine

Black Engine is an original, open-source, multi-backend C++23 engine foundation. Its central technology goals are **Black-Mesh**, the Nanite-equivalent virtualized-geometry crown system, and **Black-Horizon**, dynamic global illumination. They are strategic product goals—not claims that the complete production systems have shipped.

**Article Zero:** no third-party runtime code or middleware ships with the engine. **Potato-first** is an engineering target, not a verified GTX 1650 performance claim. Black Engine studies public engine research and independently implements its own architecture.

## Start here

- [Documentation map](docs/README.md) — where current truth, contracts, tasks, benchmarks and historical records live.
- [Current implementation status](docs/CURRENT_STATUS.md) — latest verified implementation, tests, benchmarks and limitations.
- [Master plan](docs/MASTER_PLAN.md) — product constitution and subsystem acceptance gates.
- [Active engineering backlog](docs/BACKEND_OPEN_TASKS.md) — one prioritized queue; no competing task lists.
- [Next continuation checkpoint](docs/NEXT.md) — the single active handoff.
- [RHI contract v2.2](docs/RHI_CONTRACT.md) — backend-neutral resource, synchronization, compute and submission semantics.
- [Frame Graph contract v0.3](docs/FRAME_GRAPH_CONTRACT.md) — texture-only graph compiler/executor and native backend behavior.
- [Black-Mesh product vision](research/BLACK_MESH_VISION.md) — the complete crown-system contract.
- [Black-Mesh consolidated findings](research/BLACK_MESH_FINDINGS.md) — architecture, findings, measurements and unresolved questions.
- [Research index](research/README.md) — the wider engine research library.
- [Unreal, Unity and Godot competitor intelligence](research/19-competitor-cheat-codes-unity-godot-unreal.md).

Historical wave reports and dated handoffs are retained under docs/archive/handoffs/ and indexed in docs/archive/INDEX.md. Do not use them as current project state.

## Current Black-Mesh foundation

Black-Mesh has three distinct foundations:

1. **Spike A/B:** deterministic lossless cluster construction and a conservative CPU reference hierarchy.
2. **Formal Spike C:** D3D12/Vulkan level-synchronous GPU hierarchy visibility, leaf culling and fixed-count indexed-indirect submission.
3. **CPU continuous/spatial LOD:** simplification, conservative geometric-error evaluation, recursive spatial parent representations, source ancestry, neighbor balancing, and straight-boundary seam stitching.

The CPU LOD path is a reference/vertical slice; renderer-owned runtime LOD is not implemented. The GPU hierarchy path dispatches every node at every depth; visible-frontier compaction/count-buffer drawing remains open. Streaming/residency, HZB, visibility-buffer rasterization/material resolve, production attributes/materials, and the 10-million-triangle no-manual-LOD acceptance scene remain open. **Black-Mesh is not complete and no Nanite parity or end-to-end speedup is claimed.**

The detailed truth, including the latest test state, is in [CURRENT_STATUS.md](docs/CURRENT_STATUS.md).

## Backends

Native backend implementations exist for Direct3D 12, Direct3D 11, Direct3D 9, Vulkan and OpenGL. Browser/WASM paths exist for WebGL 2, WebGL 1 and WebGPU. OpenGL ES remains unmigrated. The complete compute/storage/dispatch/indirect RHI path is currently implemented on D3D12 and Vulkan only; other backends refuse unsupported operations honestly.

The Frame Graph is currently v0.3 and texture-only. RHI compute and indirect commands are not yet graph-native buffer resources or compute passes. See the separate contracts; do not infer that a feature in one API layer exists in the other.

## Build and test on Windows

Prerequisites: Visual Studio C++ build tools, Windows SDK and CMake. Run from a Visual Studio Developer PowerShell.

Configure:
    cmake -S . -B build -G "Visual Studio 18 2026" -A x64

Debug:
    cmake --build build --config Debug --parallel 1
    ctest --test-dir build -C Debug --output-on-failure -j 1

Release:
    cmake --build build --config Release --parallel 1
    ctest --test-dir build -C Release --output-on-failure -j 1

Fresh reference-workstation verification on 2026-11-16: both Debug and Release builds passed. Each CTest run registered 37 tests; 36 enabled tests passed, zero failed, and one Intel Vulkan-iGPU test remained disabled. The disabled test is not counted as a pass. Native RHI and renderer integration tests create real devices and require corresponding drivers. See CURRENT_STATUS.md for the exact snapshot and compiler warnings.

Browser targets are built separately for WebGL 2.0, WebGL 1.0 and WebGPU using scripts under tools/browser/. WebGPU uses a first-party C ABI and JavaScript-library shim over navigator.gpu; no third-party runtime is bundled. Emscripten is build-time only.

## Benchmarks and evidence

Benchmark source and raw evidence live under tools/benchmark/ and docs/benchmarks/. Read [benchmark provenance and methodology](docs/benchmarks/README.md) before citing any number.

The paired 20k shared-static Release Frame Graph campaign reports native GPU timestamps as well as CPU timing. In that workload, graph-mode GPU p50 was 7.5% higher on D3D12 and 3.1% higher on Vulkan; CPU differences were small and within run-to-run noise. The graph path did not demonstrate a performance win or VRAM saving.

The Spike C GPU fanout campaign is a workload sensitivity measurement, not a culling speedup. GPU correctness is checked against CPU flat/hierarchy oracles; the 31-cluster fixture (20 visible / 11 rejected) is a correctness fixture, while the separate 2,048-cluster / 131,072-triangle capture is a measurement workload. No 10M-triangle performance claim or end-to-end VRAM reduction is established.

## Demo

Run build\Debug\black_engine.exe or build\Release\black_engine.exe. Select a native backend with BLACK_ENGINE_BACKEND: d3d12 (default), vulkan, opengl, d3d11 or d3d9. Browser demos use tools/browser/.

Black Engine is part of the Black Series: **BE** = Black Engine · **BS** = Blackstream · **BK** = Blackout Kit.
