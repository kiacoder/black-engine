# BLACK ENGINE — BACKEND OPEN TASKS
> Snapshot: 2026-11-13 night. This is the authoritative open-task list for the multi-backend campaign. Status words are used strictly: *implemented* = code exists; *verified* = ran end-to-end on hardware; *planned* = neither.

## 0. CLOSED (do not reopen)

| Item | Evidence |
|---|---|
| RHI contract v1.0→v1.3, six families, five tiers, factory honesty | `docs/RHI_CONTRACT.md`, `tests/rhi_capabilities_tests.cpp` |
| Backend #1 Direct3D 12 | `engine/rhi/rhi_d3d12.cpp`; user-verified |
| Backend #2 Vulkan 1.3 | `engine/rhi/rhi_vulkan.cpp`; user-verified |
| Backend #3 OpenGL 4.6 core | `engine/rhi/rhi_opengl.cpp`; user-verified |
| Backend #4 WebGL 2.0 (WASM) | `engine/rhi/rhi_webgl.cpp`; headless Chromium pixel-readback PASS + user browser pass |
| Backend #5 WebGPU 1.0 (WASM) | `engine/rhi/rhi_webgpu.cpp` + first-party C ABI (`rhi_webgpu_abi.h`) + `--js-library` shim (`tools/browser/webgpu_shim.js`); CDP-driven headless Chromium pixel-readback PASS (`tools/browser/verify_webgpu.mjs`, delta=436, deviceErrors=0) + Director browser flight pass (2026-11-13, "works good") |
| Native CTest | 11/11 in Debug and Release |
| emsdk 7.0 install/activation, Article Zero verdict on emdawnwebgpu, first-party WASM build | `docs/RHI_HOSTING_CONTRACT.md`, `tools/browser/` |

## 1. UNMIGRATED FAMILIES (the Director's top priority)

| # | Task | Blocker / gate | Notes |
|:---:|---|---|---|
| 1.1 | **OpenGL ES backend** | **Android device pending** from Director (`adb devices` empty) | NDK 28.2 has GLES3/EGL headers; ESSL 320 canonical sources validated (`engine/shaders/demo_es.*`, glslc + spirv-val). Target Android/EGL; 30-frame hidden-surface suite + user flight on device. No native Windows EGL exists — ANGLE is third-party runtime, forbidden. |
| 1.1b | **WebGL 1.0 tier** | ✅ DONE 2026-11-14 — `engine/rhi/rhi_webgl1.cpp` (ESSL 100, no VAO/UBO, 16-bit indices converted, Minimal tier); headless CDP pixel-readback PASS; Director browser pass pending. |
| 1.2 | **WebGL 1.0 tier** | Needs an ESSL 100 dialect + reduced draw path | WebGL 2.0 done; 1.0 = Minimal tier (no VAO/UBO/uint indices). Browser harness already host-ready. |
| 1.3 | **D3D11 fallback tier** | ✅ DONE 2026-11-14 — `engine/rhi/rhi_d3d11.cpp` (FL cascade 11_1→10_0, tier honesty, constant-buffer push emulation, DISCARD swap chain — FLIP deferred to optimization rewrite); pixel-verified RTX 4060; Director demo pass pending. |
| 1.4 | **Ancient D3D9/10 tier** | ✅ D3D9 DONE 2026-11-14 — `engine/rhi/rhi_d3d9.cpp` (Minimal tier, UP draws, 16-bit index conversion, SM 3.0→2.0 fallback, D24S8 depth substitution documented); pixel-verified on Intel UHD. D3D10: no standalone runtime ships on modern Windows — served by D3D11 FL 10_x (recorded in the contract). |
| 1.5 | **Older-version reduced paths** within migrated families | Registry maps versions; backends do not yet implement reduced tiers | Vulkan 1.0/1.1 (Advanced), GL 3.3/2.1 (Modern/Classic), GLES 3.0/2.0 (Modern/Minimal). Capability table is a design claim until each path runs. |

## 2. VERIFICATION HARDENING (2.1/2.2/2.3/2.4 DONE 2026-11-13 night; 2.5 partially)

| # | Task | Status + evidence |
|:---:|---|---|
| 2.1 | Pixel-readback assertions in native suites | ✅ `IDevice::ReadSwapChainPixels` (contract v1.4) implemented on D3D12/Vulkan/OpenGL; all three suites assert centroid+corner pixels. **Found 3 real bugs:** Vulkan suite's uint64-hex identity matrix was half-zero (triangle clipped away since day one); `WaitForValue` waited any-older fence (host wait raced the live frame); GL readback flip used region height instead of framebuffer height (subregion reads unflipped). |
| 2.2 | Non-RTX hosts: AMD, Intel iGPU, Vulkan on Linux | ⚠️ partial — **Intel UHD (RaptorLake-S) verified for D3D12 + OpenGL** (`rhi_d3d12_igpu`, `rhi_opengl_igpu`, GL runs on the iGPU natively via WGL). Vulkan iGPU: Intel driver segfaults at first acquire/render (device creation + swap chain + pipeline all succeed; crash is driver-internal) — test DISABLED with evidence in CMakeLists. AMD/Linux: still open. |
| 2.3 | Potato-first reference tier | ⚠️ partial — Intel UHD iGPU now runs D3D12 + GL with pixel verification (first potato-tier data); GTX 1650 discrete still untested. |
| 2.4 | Formal performance benchmark | ✅ `tools/benchmark/bench.cpp` + `run_bench.ps1`: p50/p95/p99 CPU frame time, GPU/RAM PDH samples, binary size, build time; baselines in `docs/benchmarks/2026-11-13.jsonl`. Caveat recorded there: D3D12/Vulkan present-path throttles at the display cadence (~165 Hz) with vsync off — the rewrite's timing needs present-queue analysis. |
| 2.5 | Pixel-readback + full user visual pass for browser/mobile hosts once they exist | WebGL/WebGPU: browser harness readback already PASSes; Director browser pass done for both. |

## 3. ARCHITECTURE DEBT (known, documented, not disguised)

| # | Task | Evidence |
|:---:|---|---|
| 3.1 | Graduate `SlotTable<T>` from per-backend copies into a shared engine container | Duplicated in `rhi_d3d12.cpp`, `rhi_vulkan.cpp`, `rhi_opengl.cpp`, `rhi_webgl.cpp`. |
| 3.2 | Single source of truth for canonical shader strings | Duplicated between `renderer.cpp` and each backend; a drift once broke Vulkan (`a9e0046`). A content-hash registry is the fix. |
| 3.3 | Replace WebGL's `glFinish`-per-destroy binary-fence emulation with a real deferred policy | Honest Classic-tier emulation today, but slow. |
| 3.4 | Lift v1 limits deliberately: upload-heap-only buffers, single depth target, single swap chain, single command encoder, one 64-byte push-constant block | Each is documented as v1 scope in the contract; generalize only with measurements. |
| 3.5 | General shader ingestion (Vulkan build-time DDC, GL/WebGL driver compile, WGSL future) | Identity-matching canonical sources is honest but not a shader system. |
| 3.6 | Frame-graph contract (passes declare resources; scheduler resolves barriers) | Phase 1.0 deliverable in `MASTER_PLAN.md`; prerequisite for the optimization rewrite. |
| 3.7 | `BlackEngine_Diagnose()` — device caps, budgets, timings, verification state | Phase 1.0 deliverable; also feeds the future MCP server. First step shipped: `Renderer::LastError()` + per-process diagnostics (errors are data). |

## 4. THE PROMISED REWRITE — measured optimization pass

**4.5 re-attempt at scale (2026-11-14): MERGED, mixed verdict.** The bench gained a scene-scale knob (`BLACK_ENGINE_BENCH_INSTANCES=N`: grid of N MeshInstance cubes sharing one MeshData, spacing 1.4, camera pulled back for grids) plus an honest `BLACK_ENGINE_BENCH_LABEL` field in the JSON. Validation: CPU frame time scales linearly ~93 ns/draw (N=256 → 0.53 ms, N=20000 → ~1.9 ms; d3d12 and vulkan agree), and p50 run-to-run spread at N=20000 is ~5% (1.93–2.03 ms across 3 identical runs) — statistically usable, unlike the 2-cube noise floor. Baselines appended to `docs/benchmarks/2026-11-14.jsonl` (`instances:20000`, `opt:"baseline"` era rows are the two unlabeled rows; caveat: d3d12 baseline min-of-runs 1.877 vs the earlier 3-run stability set 1.93–2.03 — machine load drifts a few percent between sessions).
**Verdict:** vulkan clear win (baseline min 1.758 ms → 4.5 min 1.507 ms, ≈ −14%); d3d12 marginal (baseline min 1.877 → 1.816, ≈ −3%, borderline vs the ~5% noise). 4.5 merged in `engine/renderer.cpp` (consecutive identical VB/IB binds skipped inside the batch loop; per-batch push constants kept — they differ per instance). Caveat stated honestly: the grid scene shares ONE mesh across all instances, so 4.5 is measured at its best case; scenes with alternating meshes will save less.
**4.5/4.1 first attempts (2026-11-14): UNMEASURABLE at the current 2-cube demo scale.** The unthrottled bench's run-to-run noise (identical builds measured p50 = 2.0, 2.9, 6.3 ms) exceeds any plausible effect of skipping one redundant bind pair per frame or staging two small buffer uploads. Verdicts recorded per the merge rule: **not merged** (4.5 reverted). Required next: a scene-scale knob in the bench (e.g. BLACK_ENGINE_BENCH_INSTANCES=N — N cube instances across N meshes) to amplify per-draw effects above the noise floor, THEN re-attempt 4.5/4.1/4.4 with statistically valid comparisons (min-of-runs or fixed multi-run medians).

**What was actually promised:** after the user asked "if rewriting makes the engine faster, please rewrite", the Contract Owner answered honestly that *retyping identical GPU calls gains zero fps* — real gains are structural. The promise is a **measured optimization rewrite**, not a blind rewrite: each change ships with before/after numbers. The Director scheduled it "in the end... all the optimizations... all of them", after the backend campaign.

| # | Optimization | Baseline | Success gate |
|:---:|---|---|---|
| 4.1 | Default-heap + staging-copy uploads (replace HOST_VISIBLE/upload-heap path) | Current buffer creation copies on the CPU into upload heaps in all four backends | Lower CPU frame cost, measured p50/p99 |
| 4.2 | Barrier batching + frame-graph scheduling (§3.6 first) | Per-pass barriers in D3D12/Vulkan/WebGL backends | Fewer GPU stalls, measured |
| 4.3 | Async compute queues / multithreaded command recording | Single encoder per device | Sustained fps under load, measured |
| 4.4 | Command-buffer reuse patterns + PSO precaching | One-time pipeline creation at init; no reuse policy | Reduced stutter on scene mutation (M/N), measured |
| 4.5 | Fewer redundant state changes per draw | Per-draw binds of the same pipeline/UBO | CPU-side frame-time reduction, measured |
| 4.6 | Per-subsystem RAM/VRAM budgeting + Black allocators | `GetProcessMemoryInfo`/PDH totals only | `BlackEngine_Diagnose()` proves budgets |
| 4.7 | Binary size / cold-init / build-time tracking in CI-style verification | ad-hoc measurements | Reproducible table per commit |

**Rule (non-negotiable):** "Refuse, don't fake" + "Verified, not promised". No optimization is claimed without a before/after measurement on the reference tier. A rewrite that cannot be measured does not merge.

## 5. AFTER THE BACKEND CAMPAIGN

- Asset import (first-party `.bsx` / OBJ loader) — prerequisite for Black-Mesh.
- Black-Mesh Spike A (cluster builder) → Spikes B–E → the ≥10M-triangle "holy crap" demo.
- Black Engine MCP server (every editor capability accessible to AI agents) — future requirement, not implemented.

---
*Owner: Contract Owner. Amend this file in the same commit as any status change. When in doubt: Article Zero, the Pillars, and the Verification Standard decide.*
