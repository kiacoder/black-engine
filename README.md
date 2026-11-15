# ⬛ Black Engine

Black Engine is an open-source, multi-backend engine foundation for researching **Black-Mesh** (the Nanite-equivalent virtualized-geometry crown system) and **Black-Horizon** (dynamic global illumination). These are strategic product goals, not shipped production systems. Article Zero: no third-party runtime code ships with the engine. Potato-first is a design target, not a verified GTX 1650 performance claim.

## Project truth and current status

- **Constitution and architecture:** [MASTER_PLAN.md](docs/MASTER_PLAN.md)
- **Current implementation and verification snapshot:** [CURRENT_STATUS.md](docs/CURRENT_STATUS.md)
- **Authoritative open-task and measurement ledger:** [BACKEND_OPEN_TASKS.md](docs/BACKEND_OPEN_TASKS.md)
- **RHI contract:** [RHI_CONTRACT.md](docs/RHI_CONTRACT.md)
- **Frame Graph contract:** [FRAME_GRAPH_CONTRACT.md](docs/FRAME_GRAPH_CONTRACT.md)
- **Black-Mesh product vision and completion gates:** [BLACK_MESH_VISION.md](research/BLACK_MESH_VISION.md)
- **Black-Mesh research index:** [research/README.md](research/README.md)
- **Competitor intelligence:** [Unreal, Unity, and Godot engineering techniques](research/19-competitor-cheat-codes-unity-godot-unreal.md)
- **Latest engineering handoff:** [2026-11-15 Wave 10 RHI hardening](docs/HANDOFF-2026-11-15-wave10-rhi.md)
- **Wave 9 GPU hierarchy renderer baseline:** [Wave 9 handoff](docs/HANDOFF-2026-11-15-wave9.md)

The current verified Black-Mesh renderer performs level-synchronous top-down hierarchy visibility propagation on D3D12 and Vulkan. Nodes are packed root-to-leaf and dispatched one depth at a time; a leaf pass consumes parent visibility and emits fixed-count indexed-indirect commands. Integration tests verify GPU command readback against CPU flat and hierarchy oracles, repeated frames, scene-transform rebuilds, and presented pixels. This avoids repeated per-leaf ancestor walks, but it is not yet a compacted visible frontier: every node in each level is dispatched, including nodes whose parent was rejected. Visible-ID compaction/count-buffer indirect, visibility-buffer rasterization and material resolve, HZB occlusion, continuous LOD, shared-child DAG deduplication, virtualized residency/streaming, general multi-material submission, production asset tooling, and GPU performance/VRAM proof remain open. See the vision and live ledger rather than treating a spike as product completion.

The RHI has native implementations for D3D12, D3D11, D3D9, Vulkan, and OpenGL, plus browser/WASM WebGL 2, WebGL 1, and WebGPU paths. The complete compute/storage/fixed-count indexed-indirect path is implemented only on D3D12 and Vulkan. OpenGL ES remains unimplemented. See [CURRENT_STATUS](docs/CURRENT_STATUS.md) for backend-specific verification and limitations.

## Build and test (Windows)

Prerequisites: Visual Studio C++ build tools, Windows SDK, and CMake. From a Visual Studio Developer PowerShell:

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Debug --parallel
ctest --test-dir build -C Debug --output-on-failure

cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

CPU-only suites do not require a GPU. Native RHI and renderer integration suites create real devices and render through hidden windows; they require corresponding drivers. The 2026-11-15 verification snapshot records **29 registered tests, 28 enabled and passing, and one disabled Intel Vulkan-iGPU test** due to a documented driver crash. Re-run the commands above for the current machine; the live result belongs in [CURRENT_STATUS](docs/CURRENT_STATUS.md).

Browser targets are built separately for WebGL 2.0, WebGL 1.0, and WebGPU using scripts under `tools/browser/`. WebGPU uses a first-party C ABI and JS-library shim over `navigator.gpu`; no third-party runtime is bundled. Emscripten is build-time only.

## Benchmarks and evidence

Benchmark source and raw evidence live under [tools/benchmark](tools/benchmark/) and [docs/benchmarks](docs/benchmarks/). The final 2026-11-15 paired Release 20k direct-versus-Frame-Graph campaign reports native GPU timestamps as well as CPU timing. In that workload, Frame Graph GPU p50 was **7.5% higher on D3D12 and 3.1% higher on Vulkan**; CPU differences were small and within run-to-run noise. No frame-time speedup or VRAM-saving claim is made. Raw JSONL rows and methodology are documented in [the benchmark README](docs/benchmarks/README.md).

GPU culling correctness is verified by comparing GPU-generated indirect commands with CPU flat and hierarchy oracles. The 20-visible/11-rejected cluster fixture is a correctness/workload observation, not a performance claim. Black-Mesh compute-only duration and end-to-end VRAM impact remain to be measured.

## Demo

Run `build\Debug\black_engine.exe` or `build\Release\black_engine.exe`. Select a native backend with `BLACK_ENGINE_BACKEND` (`d3d12` default, `vulkan`, `opengl`, `d3d11`, or `d3d9`). Browser demos use the scripts in `tools/browser/`.

Black Engine is part of the Black Series: **BE** = Black Engine · **BS** = Blackstream · **BK** = Blackout Kit.
