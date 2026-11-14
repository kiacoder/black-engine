# Black Engine current status

**Snapshot:** 2026-11-13 (night, backend #5 WebGPU migrated & headless pixel-verified). Continuation context: [`HANDOFF-2026-11-13.md`](HANDOFF-2026-11-13.md).

## Verified implementation

- Windows C++23 / CMake; CPU-tested engine layer (BlackMath, geometry validation, camera, scene with generation-checked handles, fence-tagged deferred retirement).
- **RHI contract v1.3** ([`RHI_CONTRACT.md`](RHI_CONTRACT.md), `engine/rhi/`): six registered families, five capability tiers, version-to-tier mapping normative and CPU-tested; factory reports unmigrated families honestly.
- **Five backends migrated behind the contract:**
  - **Direct3D 12 (backend #1, priority 1)** — user-verified through the RHI path ("tested. working. amazing").
  - **Vulkan (backend #2, priority 2)** — Vulkan 1.3 dynamic rendering, loader loaded dynamically, GLSL-to-SPIR-V via build-time glslc (DDC model). Headless-verified: 30 frames, hidden window, RTX 4060.
  - **OpenGL (backend #3, priority 3)** — GL 4.6 core via first-party WGL bootstrap (3.3 fallback / legacy-1.1 floor reported honestly by tier), driver-compiled GLSL, default-framebuffer rendering. Headless-verified: 30 frames, RTX 4060.
  - **WebGL 2.0 (backend #4, priority 6)** — first-party C++ → WASM via emcc 7.0, ESSL 300, browser canvas as surface; **headless Chromium pixel readback PASS** (`glError=0`) and **user-verified in a browser**.
  - **WebGPU (backend #5, priority 5)** — first-party C ABI (`rhi_webgpu_abi.h`) + `--js-library` shim on `navigator.gpu` (the emdawnwebgpu Dawn port is forbidden and unused); WGSL canonical module; Modern tier honestly reported; real async fence retirement via `onSubmittedWorkDone`; **CDP-driven headless Chromium pixel readback PASS** (delta=436, deviceErrors=0) via `tools/browser/verify_webgpu.mjs`. Director browser flight pass pending.
- **Registry:** six families — Direct3D, Vulkan, OpenGL, WebGL (migrated, WASM target only), OpenGL ES (4), WebGPU (5). Metal dropped by Director directive. OpenGL ES / WebGPU report absence honestly (unmigrated); WebGL reports absence honestly in the native build (compiled only in the WASM target).
- Renderer (`black::Renderer`, pimpl) is backend-agnostic; the app selects the family at `Initialize` (default Direct3D); the demo honors `BLACK_ENGINE_BACKEND=vulkan|opengl`.
- Per-process diagnostics in the title: backend name, window size, fps (0 when idle — dirty-gated render), BE-only GPU utilization/VRAM (PDH, PID-filtered), private-commit RAM. Inverted-Y look toggle (I key) with title marker.
- Application icon embedded from the Black Cube logo; per-frame diagnostics title; GetAsyncKeyState polling with IME detached.

## Verification matrix (the honest one)

| Backend | Automated (headless, hidden window) | User visual verification |
|---|---|---|
| Direct3D 12 | ✅ 30-frame suite | ✅ RHI build verified (Debug); Release spot-checked |
| Vulkan | ✅ 30-frame suite | ✅ user-verified (2026-11-13 evening) |
| OpenGL | ✅ 30-frame suite | ✅ user-verified (2026-11-13 evening) |
| WebGL 2.0 (WASM) | ✅ headless Chromium pixel readback | ✅ user-verified in browser (2026-11-13, "working perfectly") |
| WebGPU (WASM) | ✅ CDP-driven headless Chromium pixel readback | ✅ Director-verified in browser (2026-11-13, "works good") |
| OpenGL ES | ❌ unmigrated (Android device pending) | ❌ |
| D3D11 fallback (FL 10–11.1) | ✅ suite 30-frame + pixel readback | ⏳ Director demo pass pending |
| D3D9 Minimal | ✅ suite 30-frame + pixel readback (Intel UHD) | ⏳ Director demo pass pending |

- Last CTest report: **16 passed + 1 disabled in Release** (D3D11 + D3D9 suites added) (14 registered; `rhi_vulkan_igpu` disabled — Intel Vulkan driver segfault, evidence in CMakeLists). Debug spot-checked. (geometry_validation, black_math, camera, mesh_ownership, scene, retirement, process_diagnostics, rhi_capabilities, rhi_d3d12, rhi_vulkan, rhi_opengl).
- Git history: milestone series `daf5141` → `96b45ab` → `9b4514e` → `29887ba` → `a9e0046` → `fcd1f4e` → `960d5f7` → `e0b7551` → `36d64be` → `7b9c9d9` → `079e6cd`.

## Hardware and claims

- Host: NVIDIA GeForce RTX 4060 Laptop GPU. All backend verification so far runs on this one machine — **no AMD/Intel-GPU/Vulkan-on-Linux runs yet**; the contract's tier table is a design claim until then.
- **Pixel verification (contract v1.4): all three native backends assert rendered pixels** (centroid + corner) inside the suites. Found and fixed 3 real bugs (broken suite identity matrix, wait-any-older fence race, GL subregion flip). Baselines recorded in `docs/benchmarks/2026-11-13.jsonl`.
- No GTX 1650/iGPU run yet (potato-first reference tier), no formal performance benchmark.

## Immediate next actions (open backend tasks — see docs/BACKEND_OPEN_TASKS.md)

1. **Unmigrated families:** OpenGL ES (Android/EGL — device pending from the Director).
2. **Remaining versions/tiers:** WebGL 1.0 (Minimal), D3D11 fallback tier, ancient D3D9/10 tier, GLES 3.0/2.0 tiers, Vulkan/GL older-version reduced paths. The registry maps versions; each reduced tier still needs a real backend path.
3. **Verification hardening:** pixel-readback assertions for D3D12/Vulkan/OpenGL; non-RTX/AMD/Intel and Linux Vulkan runs; potato-tier (GTX 1650 / iGPU) run; formal performance benchmark.
4. **Architecture debt:** deduplicate SlotTable and canonical shader strings; replace WebGL's glFinish binary-fence emulation; lift v1 limits (upload-heap-only buffers, single depth target/swap chain/encoder).
5. **The promised measured optimization rewrite:** staging uploads, frame graph as data, async compute, barrier batching, command-buffer reuse, PSO precaching — each with before/after measurements.
6. Then asset import and Black-Mesh spikes per `MASTER_PLAN.md`.

## Project-wide requirement

Everything in the future editor must be controllable and inspectable via MCP; the MCP server is a future roadmap task, not implemented. Article Zero stands: no third-party runtime code — platform APIs only. See `MASTER_PLAN.md`, `RHI_CONTRACT.md`, `HANDOFF-2026-11-13.md`.
