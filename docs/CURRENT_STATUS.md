# Black Engine current status

**Snapshot:** 2026-11-13. Detailed continuation context: [`HANDOFF-2026-11-13.md`](HANDOFF-2026-11-13.md).

## Verified implementation

- Windows C++23 / CMake prototype; D3D12 swap chain, depth target, inline OS-compiled shader.
- First-party BlackMath, perspective camera and free-fly camera state.
- CPU geometry validation, mesh ownership, generation-safe scene handles, scene revision tracking.
- Scene mutations reconcile a renderer snapshot; M moves a cube and N adds/removes one.
- **Live scene updates were visually verified by the user on 2026-11-13:** M/N behavior correct, no visible stutter or rendering error.
- Scene reconciliation no longer performs a full GPU wait. Retired mesh buffers are held by a fence-tagged deferred retirement queue (`engine/deferred_retirement.h`, CPU-tested) and released once the fence proves submitted work no longer references them.
- **Deferred-retirement build fully verified by the user on 2026-11-13:** M/N live scene updates, camera look, and movement all smooth (vertical Space/Ctrl lag was diagnosed as IME interference and fixed via IME detach + `GetAsyncKeyState` polling).
- **Renderer extracted into `engine/renderer.h/.cpp` (pimpl):** the D3D12 renderer is no longer housed in `apps/engine/main.cpp`. The renderer owns all GPU state (device, swap chain, queue, fences, pipeline, mesh cache, retirement); the application owns the window, input, camera and the `black::Scene`, and hands it to `Renderer::Render(const Scene&)`. View/projection are application state passed via `SetView`/`SetProjection`. The public header stays free of `windows.h`.
- **Per-process diagnostics in the title** (`engine/process_diagnostics.h/.cpp`): frames presented per second, GPU utilization + dedicated GPU memory from PDH counters filtered to the BE process id (never other apps), and private-commit RAM via `GetProcessMemoryInfo`. FPS is 0 when idle because rendering is dirty-gated.
- **D3D12 re-home verified by the user on 2026-11-13:** the demo runs through the RHI contract (`IDevice`) — the renderer is backend-agnostic and the Direct3D 12 backend is backend #1.
- **RHI contract frozen (2026-11-13, v1.1):** `engine/rhi/` + [`RHI_CONTRACT.md`](RHI_CONTRACT.md). Five backend families registered with honest capability tiers (Direct3D, Vulkan, OpenGL, OpenGL ES, WebGPU — Metal dropped by Director directive). Direct3D migrated; others report their absence honestly through the factory.
- **OpenGL backend migrated (backend #3):** GL 4.6 core via first-party WGL bootstrap, driver-compiled GLSL, default-framebuffer rendering. Headless-verified: 30 frames on the RTX 4060. **WebGL added to the registry** (family 6, honest no-compute tiers).
- Last build succeeded; last CTest report: **11/11 passed** (geometry_validation, black_math, camera, mesh_ownership, scene, retirement, process_diagnostics, rhi_capabilities, rhi_d3d12, rhi_vulkan, rhi_opengl).

## Hardware and claims

- Most recent host identity: NVIDIA GeForce RTX 4060 Laptop GPU + Intel UHD Graphics; functional validation on the RTX 4060 path.
- No GTX 1650/iGPU rendering test, no formal CPU/GPU performance benchmark, and no measured camera latency comparison.
- Do not equate CPU CTest success with D3D12 or GPU visual validation. The deferred-retirement change has CPU tests and a successful build but the GPU-visible behavior after it has **not** been re-verified by the user yet.

## Immediate next action

No pending user verification of behavior. The renderer-extraction refactor has CPU tests and a successful build but **has not been GPU-visually re-verified by the user** (expected: identical behavior). After that: decide the non-indexed mesh contract, then asset import / frame-graph contract per `MASTER_PLAN.md`. A first git commit of this state is recommended (the repo still has none).

## Project-wide requirement

Everything in the future editor must be controllable and inspectable via MCP; the MCP server is a future roadmap task, not implemented. Preserve Article Zero: no third-party runtime code. See `MASTER_PLAN.md` and `HANDOFF-2026-11-13.md`.
