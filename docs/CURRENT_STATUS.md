# Black Engine current status

**Snapshot:** 2026-11-13 (evening, post multi-backend milestone). Continuation context: [`HANDOFF-2026-11-13.md`](HANDOFF-2026-11-13.md).

## Verified implementation

- Windows C++23 / CMake; CPU-tested engine layer (BlackMath, geometry validation, camera, scene with generation-checked handles, fence-tagged deferred retirement).
- **RHI contract v1.3** ([`RHI_CONTRACT.md`](RHI_CONTRACT.md), `engine/rhi/`): six registered families, five capability tiers, version-to-tier mapping normative and CPU-tested; factory reports unmigrated families honestly.
- **Three backends migrated behind the contract:**
  - **Direct3D 12 (backend #1, priority 1)** — user-verified through the RHI path ("tested. working. amazing").
  - **Vulkan (backend #2, priority 2)** — Vulkan 1.3 dynamic rendering, loader loaded dynamically, GLSL-to-SPIR-V via build-time glslc (DDC model). Headless-verified: 30 frames, hidden window, RTX 4060.
  - **OpenGL (backend #3, priority 3)** — GL 4.6 core via first-party WGL bootstrap (3.3 fallback / legacy-1.1 floor reported honestly by tier), driver-compiled GLSL, default-framebuffer rendering. Headless-verified: 30 frames, RTX 4060.
  - **WebGL 2.0 (backend #4, priority 6)** — first-party C++ → WASM via emcc 7.0, ESSL 300, browser canvas as surface; **headless Chromium pixel readback PASS** (`glError=0`, drawn pixel differs from clear color). User browser pass pending.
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
| OpenGL ES / WebGPU | ❌ unmigrated | ❌ |

- Last CTest report: **11/11 passed in both Debug and Release** (geometry_validation, black_math, camera, mesh_ownership, scene, retirement, process_diagnostics, rhi_capabilities, rhi_d3d12, rhi_vulkan, rhi_opengl).
- Git history: multi-backend milestone series `daf5141` → `96b45ab` → `9b4514e` → `29887ba` → `a9e0046` → `fcd1f4e`.

## Hardware and claims

- Host: NVIDIA GeForce RTX 4060 Laptop GPU. All backend verification so far runs on this one machine — **no AMD/Intel-GPU/Vulkan-on-Linux runs yet**; the contract's tier table is a design claim until then.
- Headless 30-frame tests verify device/swap-chain/pipeline/draw/present paths execute and sync — they do not yet read pixels back; pixel-readback verification is the planned hardening step.
- No GTX 1650/iGPU run yet (potato-first reference tier), no formal performance benchmark.

## Immediate next actions

1. **User visual pass on Vulkan and OpenGL** via `BLACK_ENGINE_BACKEND` (controls, M/N, resize, diagnostics title).
2. Pixel-readback verification inside the backend suites (render → read → assert), closing the last verification gap.
3. OpenGL ES / WebGPU / WebGL backends — **hosting contract** ([`RHI_HOSTING_CONTRACT.md`](RHI_HOSTING_CONTRACT.md)). emsdk 7.0.0 installed/activated; first-party WASM+WebGL smoke build validated → **WebGL is the first implementable family**. WebGPU's emdawnwebgpu port rejected by Article Zero (third-party runtime); a first-party C-ABI/JS shim is the compliant path. GLES still needs the Android device the Director will connect.
4. The Director's optimization pass (staging uploads, frame graph, async compute) with before/after measurements; asset import; Black-Mesh spikes per `MASTER_PLAN.md`.

## Project-wide requirement

Everything in the future editor must be controllable and inspectable via MCP; the MCP server is a future roadmap task, not implemented. Article Zero stands: no third-party runtime code — platform APIs only. See `MASTER_PLAN.md`, `RHI_CONTRACT.md`, `HANDOFF-2026-11-13.md`.
