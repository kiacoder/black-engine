# ⬛ Black Engine

Black Engine is an open-source engine foundation for researching virtualized geometry (**Black-Mesh**) and dynamic global illumination (**Black-Horizon**); those systems are roadmap goals, not shipped features. Zero third-party runtime dependencies (Article Zero). Potato-first is a target, not a verified GTX 1650 performance claim. Learnable in an afternoon.

- **Constitution:** [docs/MASTER_PLAN.md](docs/MASTER_PLAN.md)
- **Current status:** [docs/CURRENT_STATUS.md](docs/CURRENT_STATUS.md) · [open tasks and Phase B measurements](docs/BACKEND_OPEN_TASKS.md)
- **Historical handoff:** [docs/HANDOFF-2026-11-13.md](docs/HANDOFF-2026-11-13.md) (dated continuation; not a live worktree report)
- **Backend status:** Native D3D12, D3D11, D3D9, Vulkan, and OpenGL; browser/WASM WebGL 2, WebGL 1, and WebGPU. OpenGL ES remains unmigrated. See [RHI contract](docs/RHI_CONTRACT.md).
- **Director:** Kiacoder · built by an AI fleet under one director

## Build the foundation (Windows)

Prerequisites: Visual Studio C++ build tools, Windows SDK, and CMake. From a Visual Studio Developer PowerShell:

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
.\build\Debug\black_engine.exe
```

CPU-only CTest suites do not require a GPU. Native RHI suites create real devices and render through hidden windows; they require the corresponding drivers. Verification on 2026-11-14: **18 CTest tests registered, 17 enabled passed, 1 disabled (`rhi_vulkan_igpu`, documented Intel Vulkan driver crash) in both Debug and Release**. Check [CURRENT_STATUS](docs/CURRENT_STATUS.md) for the dated verification snapshot.

The browser scene is built separately for **WebGL 2.0**, **WebGL 1.0**, and **WebGPU** with the scripts under `tools/browser/`. WebGPU uses a first-party C ABI and `--js-library` shim over `navigator.gpu`; the Dawn-derived emdawnwebgpu port is forbidden by Article Zero and is not used. Emscripten is build-time only; no third-party runtime code ships.

The native demo runs the scene on supported native backends; select with `BLACK_ENGINE_BACKEND` (`vulkan`, `opengl`, `d3d11`, `d3d9`; default D3D12). The title bar reports backend, window size, presented FPS (0 when idle because rendering is dirty-gated), and per-process RAM/GPU diagnostics when counters are available. Press **I** to toggle inverted-Y look.

The native demo opens a window and draws instances of an indexed, vertex-colored cube through the selected backend. A CPU-side scene validates mesh data and provides generation-checked handles. M moves the left cube; N adds/removes a third cube. Live scene updates were visually verified in the dated handoff. The renderer caches GPU meshes by shared ownership identity, refreshes transforms separately from structural changes, and retires stale resources through each backend's lifetime policy. This remains a small prototype: no general scene graph, materials, non-indexed scene draw path, or asynchronous/batched staging-upload architecture is shipped. `BlackMath` provides row-major matrices with row-vector multiplication, right-handed view space, and D3D [0,1] perspective depth. The free-fly camera uses aspect-correct perspective and D32_FLOAT depth with LESS; W/A/S/D move horizontally, Space/Control vertically, right mouse looks, L switches raw/cursor compatibility, and T toggles look. Process diagnostics report RAM and, where Windows counters are available, process-filtered GPU utilization/dedicated memory. They are not GPU timestamps. The benchmark measures CPU wall time around render/update workloads; GPU execution time has not been measured. Current CPU optimization measurements and hardware limits are in [BACKEND_OPEN_TASKS](docs/BACKEND_OPEN_TASKS.md). GTX 1650 performance and broad vendor coverage remain unverified.

> Black Series taxonomy: **BE** = Black Engine (this repo) · **BS** = Blackstream (studio) · **BK** = Blackout Kit
