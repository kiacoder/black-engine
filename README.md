# ⬛ Black Engine

The first truly open-source engine with virtualized geometry (**Black-Mesh**) and dynamic global
illumination (**Black-Horizon**). Zero dependencies. Potato-first. Learnable in an afternoon.

- **Constitution:** [docs/MASTER_PLAN.md](docs/MASTER_PLAN.md)
- **Handoff:** [docs/HANDOFF-2026-11-13.md](docs/HANDOFF-2026-11-13.md) · [current status](docs/CURRENT_STATUS.md)
- **Status:** D3D12 + Vulkan + OpenGL + WebGL + WebGPU backends behind one RHI contract (OpenGL ES registered, unmigrated — Android device pending); see [RHI contract](docs/RHI_CONTRACT.md), [current status](docs/CURRENT_STATUS.md) and [2026-11-13 handoff](docs/HANDOFF-2026-11-13.md)
- **Director:** Kiacoder · built by an AI fleet under one director

## Build the foundation (Windows)

Prerequisites: Visual Studio C++ build tools, Windows SDK, and CMake. From a Visual Studio Developer PowerShell:

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
.\build\Debug\black_engine.exe
```

The CPU-only CTest suites do not create a window or require a GPU. Backend suites (`rhi_d3d12`, `rhi_vulkan`, `rhi_opengl`) create real devices and render 30 frames through a hidden window; they require the corresponding driver.

The same scene also runs in a browser: **WebGL 2.0** via `tools/browser/build_wasm.ps1` (serve `build/wasm`) and **WebGPU 1.0** via `tools/browser/build_wasm_webgpu.ps1` (serve `build/wasm-webgpu`). WebGPU uses a first-party C ABI + `--js-library` shim on `navigator.gpu` — the Dawn-derived emdawnwebgpu port is forbidden by Article Zero and not used. Headless verification: `node tools/browser/verify_webgpu.mjs "<chrome path>" http://127.0.0.1:8766/`. Emscripten is build-time only; no third-party runtime code.

The native demo runs the same scene on every migrated backend — select with the `BLACK_ENGINE_BACKEND` environment variable (`vulkan`, `opengl`; default Direct3D 12). The title bar reports the backend, window size, frames presented per second (0 when idle — the render is dirty-gated), and per-process GPU/RAM diagnostics of Black Engine itself. Press **I** to toggle inverted-Y look.

The prototype opens a native window and draws two instances of one indexed, vertex-colored cube mesh through Direct3D 12. CPU mesh data is represented independently of the GPU buffers; the demo shares one GPU mesh between two transforms. The preceding cube demo was visually checked by the user. A small CPU-side scene now owns instances and rejects invalid meshes; generation-checked handles support add/update/remove. The renderer reconciles the scene when its revision changes without a GPU wait: retired mesh buffers are fence-tagged and released lazily once the fence proves submitted work no longer references them (dependency-free CPU policy in engine/deferred_retirement.h). This is a correctness-first retirement design, not a streaming/async-upload architecture. Press M to move the left cube; press N to add or remove a third cube. Live scene updates were visually verified by the user on 2026-11-13 (M moves the cube, N adds/removes one, no visible stutter or error). The renderer currently uploads/reuses indexed meshes; non-indexed meshes are not yet wired into its scene draw path. A small first-party `BlackMath` module provides row-major matrices with row-vector multiplication, right-handed view space, and D3D [0,1] perspective depth. The free-fly camera uses perspective projection with aspect ratio updated on resize; depth is tested against a D32_FLOAT buffer using LESS comparison. Hold the right mouse button and move to look; use W/A/S/D to move horizontally, Space to rise, and Control to descend. For touchpads, press L to switch between raw and cursor-based compatibility input, then press T to toggle look without holding a button. Press T again or Escape to stop looking; focus loss clears movement and capture. Compatibility mode uses the desktop cursor and can stop at screen edges; touchpad behavior depends on its driver. This is a small camera prototype, not a scene graph or general renderer. Shared CPU-only geometry validation runs before upload and checks vertex data, triangle-list counts, buffer-size limits, and index bounds. The Windows-provided D3D shader compiler is used, and the app waits for window events while idle rather than continuously rendering an unchanged screen. The title reports the selected adapter, window size, frames presented per second (0 when the render is dirty-gated and idle), and per-process resource usage of Black Engine itself: GPU utilization and dedicated GPU memory from Windows PDH GPU Engine/GPU Process Memory counters filtered to the BE process id, plus private-commit RAM via GetProcessMemoryInfo. Adapter-wide memory budget reporting was removed in its favor. These are process diagnostics, not a GPU-timing benchmark of a continuous frame workload. Build, CTest, perspective/depth pixel inspection, several aspect-ratio resizes, minimize, and restore were smoke-tested on an NVIDIA GeForce RTX 4060 Laptop GPU system. This is not verification on the GTX 1650 or integrated-GPU target, and no formal idle CPU/GPU benchmark has been recorded.

> Black Series taxonomy: **BE** = Black Engine (this repo) · **BS** = Blackstream (studio) · **BK** = Blackout Kit
