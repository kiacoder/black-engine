# BLACK ENGINE — BACKEND OPEN TASKS
> Snapshot: 2026-11-14. This is the authoritative open-task and Phase B measurement ledger. Status words are strict: *implemented* = code exists; *verified* = ran end-to-end on hardware; *planned* = neither. For concise current project status, see [`CURRENT_STATUS.md`](CURRENT_STATUS.md); older handoffs are dated history.

## 0. IMPLEMENTED / VERIFIED (do not reopen absent new evidence)

| Item | Evidence |
|---|---|
| RHI contract v1.0→v1.6 (v1.6 is a documentation clarification; no `IDevice` surface changed), six families, five tiers, factory honesty | `docs/RHI_CONTRACT.md`, `tests/rhi_capabilities_tests.cpp` |
| Backend #1 Direct3D 12 | `engine/rhi/rhi_d3d12.cpp`; user-verified |
| Backend #1b Direct3D 11 fallback | `engine/rhi/rhi_d3d11.cpp`; feature-level 11_1→10_0; pixel-verified |
| Backend #1c Direct3D 9 Minimal | `engine/rhi/rhi_d3d9.cpp`; pixel-verified on Intel UHD |
| Backend #2 Vulkan 1.3 | `engine/rhi/rhi_vulkan.cpp`; user-verified |
| Backend #3 OpenGL 4.6 core | `engine/rhi/rhi_opengl.cpp`; user-verified |
| Backend #4 WebGL 2.0 (WASM) | `engine/rhi/rhi_webgl.cpp`; headless Chromium pixel-readback PASS + user browser pass |
| Backend #5 WebGPU 1.0 (WASM) | `engine/rhi/rhi_webgpu.cpp` + first-party C ABI and JS shim; headless Chromium pixel-readback PASS + Director browser pass (2026-11-13) |
| WebGL 1.0 browser tier | `engine/rhi/rhi_webgl1.cpp`; ESSL 100 reduced path, CDP pixel-readback PASS; Director visual pass remains open |
| D3D11 fallback tier | `engine/rhi/rhi_d3d11.cpp`; FL 11_1→10_0 cascade, pixel-verified; Director demo pass remains open |
| D3D9 Minimal tier | `engine/rhi/rhi_d3d9.cpp`; reduced UP/index path, pixel-verified on Intel UHD; Director demo pass remains open |
| CTest snapshot (2026-11-14, both configs) | 18 registered; 17 enabled passed, 1 disabled (`rhi_vulkan_igpu`); `renderer_scene` included |
| emsdk 7.0 install/activation, Article Zero verdict on emdawnwebgpu, first-party WASM build | `docs/RHI_HOSTING_CONTRACT.md`, `tools/browser/` |

## 1. BACKEND STATUS (OpenGL ES remains unmigrated)

| # | Task | Blocker / gate | Notes |
|:---:|---|---|---|
| 1.1 | **OpenGL ES backend** | Android device and Director verification pending | NDK headers and shader tools are available, but no GLES backend is implemented. Target Android/EGL and verify on device. No native Windows EGL path is planned because ANGLE would add a third-party runtime. |
| 1.1b | **WebGL 1.0 Director browser pass** | Implementation and headless CDP pixel-readback PASS; final Director browser flight remains open. | |
| 1.2 | **D3D11 Director demo pass** | Implementation and native pixel suite pass; visual pass pending. | Feature level 10_x covers D3D10-class hardware; no standalone D3D10 runtime target. |
| 1.3 | **D3D9 Director demo pass** | Implementation and native pixel suite pass; Intel UHD pixel verification recorded; visual pass pending. | Minimal UP/index path with documented limits. |
| 1.4 | **Older-version reduced paths** within migrated families | Registry maps versions; reduced paths are not all implemented or verified. | Vulkan 1.0/1.1, GL 3.3/2.1, GLES 3.0/2.0 remain targets; claim only paths that run. |

## 2. VERIFICATION HARDENING (automated native/browser checks exist; hardware coverage remains partial)

The rows below record current verification gates, not a claim that every tier in the normative capability table has been exercised.

| # | Task | Status + evidence |
|:---:|---|---|
| 2.1 | Pixel-readback assertions in native suites | ✅ `IDevice::ReadSwapChainPixels` (contract v1.4) implemented on D3D12/Vulkan/OpenGL; these three suites assert centroid+corner pixels. **Found 3 real bugs:** Vulkan suite's uint64-hex identity matrix was half-zero (triangle clipped away since day one); `WaitForValue` waited any-older fence (host wait raced the live frame); GL readback flip used region height instead of framebuffer height (subregion reads unflipped). |
| 2.2 | Non-RTX hosts: AMD, Intel iGPU, Vulkan on Linux | ⚠️ partial — **Intel UHD (RaptorLake-S) verified for D3D12 + OpenGL** (`rhi_d3d12_igpu`, `rhi_opengl_igpu`, GL runs on the iGPU natively via WGL). Vulkan iGPU: Intel driver segfaults at first acquire/render (device creation + swap chain + pipeline all succeed; crash is driver-internal) — test DISABLED with evidence in CMakeLists. AMD/Linux: still open. |
| 2.3 | Potato-first reference tier | ⚠️ partial — Intel UHD iGPU now runs D3D12 + GL with pixel verification (first potato-tier data); GTX 1650 discrete still untested. |
| 2.4 | CPU performance benchmark | ✅ `tools/benchmark/bench.cpp` + `run_bench.ps1`: render/update CPU p50/p95/p99, process CPU, RAM, and GPU-counter availability; baselines, the 4.5 rows, and **after-side 4.8/4.9 workload rows (5 runs each, appended 2026-11-14)** are in `docs/benchmarks/2026-11-14.jsonl`. **Before-side rows are not regenerable** — the pre-change harness (`ab393a8`) predates the workload modes — so the original A/B numbers remain §4-only human records; the 4.9 re-measurement differs (see §4 and `docs/benchmarks/README.md`). The reverted 4.1 experiment's raw rows were never captured. GPU execution time is not measured; the older compositor-throttled rows are archived separately as `2026-11-13-vsync-throttled.jsonl`. |
| 2.5 | Browser user visual passes | WebGL 2.0 and WebGPU browser passes recorded complete; WebGL 1.0 headless pixel pass is complete, Director visual pass remains open. OpenGL ES awaits a device. |

## 3. ARCHITECTURE DEBT (known, documented, not disguised)

| # | Task | Evidence |
|:---:|---|---|
| 3.1 | Graduate `SlotTable<T>` from per-backend copies into a shared engine container | Duplicated across native and browser RHI implementations (`rhi_d3d12.cpp`, `rhi_vulkan.cpp`, `rhi_opengl.cpp`, `rhi_webgl*.cpp`, `rhi_webgpu.cpp`). |
| 3.2 | Single source of truth for canonical shader strings | Duplicated between `renderer.cpp` and each backend; a drift once broke Vulkan (`a9e0046`). A content-hash registry is the fix. |
| 3.3 | Replace WebGL 1/2 `glFinish`-based fence emulation with a real deferred policy where supported | Browser WebGL currently uses explicit synchronous completion emulation; profile and retain honest tier reporting. |
| 3.4 | Lift v1 limits deliberately: upload-heap-only buffers, single depth target, single swap chain, single command encoder, one 64-byte push-constant block | Each is documented as v1 scope in the contract; generalize only with measurements. |
| 3.5 | General shader ingestion (Vulkan build-time DDC, GL/WebGL driver compile, WGSL future) | Identity-matching canonical sources is honest but not a shader system. |
| 3.6 | Frame-graph contract (passes declare resources; scheduler resolves barriers) | Phase 1.0 deliverable in `MASTER_PLAN.md`; prerequisite for the optimization rewrite. |
| 3.7 | `BlackEngine_Diagnose()` — device caps, budgets, timings, verification state | Phase 1.0 deliverable; also feeds the future MCP server. First step shipped: `Renderer::LastError()` + per-process diagnostics (errors are data). |

## 4. THE PROMISED REWRITE — measured optimization pass

**4.5 re-attempt at scale (2026-11-14): MERGED, mixed verdict.** The bench gained a scene-scale knob (`BLACK_ENGINE_BENCH_INSTANCES=N`: grid of N MeshInstance cubes sharing one MeshData, spacing 1.4, camera pulled back for grids) plus an honest `BLACK_ENGINE_BENCH_LABEL` field in the JSON. Validation: CPU frame time scales linearly ~93 ns/draw (N=256 → 0.53 ms, N=20000 → ~1.9 ms; d3d12 and vulkan agree), and p50 run-to-run spread at N=20000 is ~5% (1.93–2.03 ms across 3 identical runs) — statistically usable, unlike the 2-cube noise floor. Baselines appended to `docs/benchmarks/2026-11-14.jsonl` (`instances:20000`, `opt:"baseline"` era rows are the two unlabeled rows; caveat: d3d12 baseline min-of-runs 1.877 vs the earlier 3-run stability set 1.93–2.03 — machine load drifts a few percent between sessions).
**Verdict:** vulkan clear win (baseline min 1.758 ms → 4.5 min 1.507 ms, ≈ −14%); d3d12 marginal (baseline min 1.877 → 1.816, ≈ −3%, borderline vs the ~5% noise). 4.5 merged in `engine/renderer.cpp` (consecutive identical VB/IB binds skipped inside the batch loop; per-batch push constants kept — they differ per instance). Caveat stated honestly: the grid scene shares ONE mesh across all instances, so 4.5 is measured at its best case; scenes with alternating meshes will save less.
**4.1 experiment (2026-11-14): synchronous one-buffer staging measured slower; experimental backend code reverted.** A dedicated upload-mode benchmark now separates HostVisible buffer-creation cost from render cost (`BLACK_ENGINE_BENCH_MODE=upload`, `BLACK_ENGINE_BENCH_UPLOADS`, `BLACK_ENGINE_BENCH_UPLOAD_BYTES`). DeviceLocal mode is deliberately refused by the final harness because staging is not implemented; the DeviceLocal figures below came from the temporary implementation before it was reverted. On the RTX 4060, 30 × 4 KiB / 64 KiB / 1 MiB uploads measured: D3D12 HostVisible 130/218/297 µs each vs DeviceLocal + staging 586/583/826 µs; Vulkan HostVisible 28/64/170 µs vs DeviceLocal + staging 373/405/881 µs. Each staging copy synchronously allocates resources, submits, and waits one fence, so this is **not a performance win**. Functional DeviceLocal tests pixel-matched (110,119,119; corner 5,8,13) on both backends while the experiment was active, but the tests were restored to HostVisible with the implementation revert. Honest result: neither staging implementation merges. Real 4.1 must batch many uploads through a reusable staging arena/ring and avoid a CPU wait per buffer; measure upload throughput and later frame performance before choosing default residency. Vulkan staging code was removed after testing; D3D12 restored its upload-heap implementation.

**4.8 — transform-only scene fast path (2026-11-14): implemented and measured.** The 20k D3D12 shared-mesh workload previously updated one entity per frame, causing `Renderer::Render` to enumerate all entities, rebuild cache/batch vectors, perform mesh-owner searches, and re-run retirement checks each frame. Scene now tracks overall, structure, mesh, and transform revisions; `UpdateTransform` avoids validating/copying an unchanged mesh. When only transforms change, renderer updates cached batch matrices by handle and skips full mesh/cache reconciliation. Structural or mesh revisions still take the original reconciliation path.

**D3D12 measurement:** five 20k shared-static runs had p50 median 1.650 ms (range 1.623–1.688); five transform-mutation runs after the optimization had median 1.740 ms (1.723–1.804). Earlier five mutation runs had median 4.309 ms (3.927–4.746) before optimization. Median mutation p50 decreased ~59.6% (4.309→1.740 ms); mutation-to-static overhead fell from ~2.6× to ~1.05×. This workload update is now transform-only (no mesh validation/copy); benchmark reports both render time and update+render time. Process RAM after setup/warmup in the repeated shared-scene runs was ~168–175 MiB private and ~124–130 MiB working set, with run-to-run deltas dominated by platform noise (no claim of memory reduction). Process CPU averaged about 1.05 cores / 3.3% of the 32-thread host before and after; CPU utilization did not materially change. GPU counters were unavailable (`gpuCountersAvailable:false`), so no GPU utilization/time claim is made. Vulkan 5k cross-check showed static median ~0.595 ms vs mutation median ~0.612 ms (~3%, within noise); one additional Vulkan benchmark process later crashed, so the cross-check is limited and does not support a strong Vulkan performance claim.

**Regression coverage:** `scene_tests` covers classified revision behavior and invalid-transform rejection. `renderer_scene_tests` builds a 256-entity shared-mesh scene, performs transform-only refresh, then mesh replacement/add/remove through full reconciliation. Full CTest in Debug and Release: 18 registered, 17 enabled passed, 1 disabled (Intel Vulkan-iGPU driver crash).

**4.9 — structural reconciliation owner maps (2026-11-14): measured D3D12 win for unique meshes.** `ReconcileScene` indexes old and candidate GPU caches by `shared_ptr` ownership identity via `std::owner_less`, deduplicates one GPU mesh per owner, and retires stale resources by owner-set membership. Candidate construction remains transactional: failed uploads destroy only newly created handles and preserve the previous renderer snapshot; expired weak owners retire after success. Tests cover shared/unique meshes, aliasing pointers with distinct control blocks, replacement while another entity retains the prior owner, and repeated add/remove.

**Controlled A/B method:** current uncommitted candidate source was snapshotted to isolated temp trees; the baseline copied that exact snapshot and changed only `ReconcileScene` back to prior linear scans. Separate Release build trees/executables were used. Five alternating D3D12 runs per 3k structural workload, 800 measured frames/run, 100 warmup. Unique-mesh add/remove churn: baseline p50 median 3.175 ms vs owner-map 1.633 ms (**~48.6% lower**). At 5k, three paired unique-churn samples were ~7.5 ms baseline vs ~2.6 ms map. Shared-mesh churn at 5k was near the noise band (initial pairs 1.193 vs 0.922, 1.024 vs 1.014, 0.944 vs 0.934 ms); shared-owner lookups were already cheap. Unique mesh replacement also benefits from removing repeated searches, but includes real buffer creation and has noisier tails; do not conflate it with lookup-only CPU cost. RAM was similar (~210–246 MiB private for 3k/5k unique churn) and process CPU ~1 core / ~3% of the 32-thread host. GPU counters were unavailable, so evidence is CPU wall time only. Vulkan bench crashes intermittently; no Vulkan performance claim.

**Scratch-capacity follow-up (same owner-map implementation): reverted.** Retaining reconciliation vectors/maps across calls did not improve results: at 5k unique churn, median p50 was 3.447 ms without scratch reuse vs 3.605 ms with it; shared churn was 0.872 vs 0.878 ms; unique mesh replacement was 3.237 vs 3.111 ms (within noise). Candidate p95 tails were also not better. No allocation-reuse win is claimed or kept.

Structural workload modes include shared/unique churn and mesh replacement, with scene setup outside the measured interval and operation+render in `cpuTotalMs`. Do not generalize the unique-mesh add/remove win to shared meshes, GPU time, or whole-app performance.

**4.1 iterations 2–3 (2026-11-14): batched ring → placement arena — the arena WON.** Iteration 2 (64 MiB staging ring + committed default-heap resources) was pixel-verified but measured slower than HostVisible at every size — committed-resource creation dominated. Iteration 3 replaced committed resources with `CreatePlacedResource` from ONE pre-created 64 MiB default heap (placement near-free; freed blocks fence-tagged at Submit, reused first-fit; honest failure on exhaustion). **Same-session A/B, 30-upload batches: DeviceLocal+arena 47/49/166 µs vs HostVisible 142/155/349 µs at 4 KiB/64 KiB/1 MiB — 2.1–3.2× faster at every size**, and 2.7–8.3× over iteration 2. Functional proof unchanged: `rhi_d3d12_tests` renders the reference triangle twice with identical pixel assertions — both PASS; suite 17/17 in Debug and Release. Contract v1.7 records the mechanism; the renderer's default residency stays HostVisible until a frame-level validation decides otherwise (open). 30 raw `upload-bench` rows appended spanning all three iterations.

**Current focus:** 4.9 unique-mesh structural reconciliation is supported by a D3D12 A/B above. The next performance tasks are the 4.1 frame-level validation + renderer residency decision, frame-graph/barrier scheduling, command reuse, async/parallel recording, allocator/budget accounting, and reproducible cold-start/build metrics. Each remains subject to the measurement gate below.

**What was actually promised:** after the user asked "if rewriting makes the engine faster, please rewrite", the Contract Owner answered honestly that *retyping identical GPU calls gains zero fps* — real gains are structural. The promise is a **measured optimization rewrite**, not a blind rewrite: each change ships with before/after numbers. The Director scheduled it "in the end... all the optimizations... all of them", after the backend campaign.

| # | Optimization | Baseline | Success gate |
|:---:|---|---|---|
| 4.1 | Batched default-heap + staging-arena/ring uploads (replace HOST_VISIBLE/upload-heap path) | **D3D12: DONE and frame-level validated (sub-allocated placement slabs + staging ring, kept as renderer default on D3D12). Upload 47/49/166 µs vs HostVisible 142/155/349 µs (2.1–3.2×); churn 3k −27.8%.** **Vulkan: IMPLEMENTED but BLOCKED on a `vkCmdPipelineBarrier_` segfault** — the barrier crashes when recorded at command-buffer start (before `vkCmdBeginRendering`) though an identical call after beginRendering (in `EndRenderPass`) works; reproduced for global/per-buffer/zero-barrier variants, so it is a call-position/dynamic-rendering issue, not the barrier struct. Without the barrier the copy is not visible (triangle renders as clear color). Renderer's `Api()==Vulkan` gate keeps Vulkan HostVisible, so the crashing path is not in production. Vulkan device-local integration test prototyped then disabled in the suite (triggers the crash). Browser backends (GL/D3D11/D3D9/WebGL/WebGPU) still serve host-visible for DeviceLocal — future work. Rejected D3D12 intermediates recorded in contract v1.7. | ✅ D3D12 measured; ⛔ Vulkan blocked on barrier crash; browsers open |
| 4.2 | Barrier batching + frame-graph scheduling (§3.6 first) | Per-pass barriers in D3D12/Vulkan/WebGL backends | Fewer GPU stalls, measured |
| 4.3 | Async compute queues / multithreaded command recording | Single encoder per device | Sustained fps under load, measured |
| 4.4 | Command-buffer reuse patterns + PSO precaching | One-time pipeline creation at init; no reuse policy | Reduced stutter on scene mutation (M/N), measured |
| 4.5 | Fewer redundant state changes per draw | Per-draw binds of the same pipeline/UBO | CPU-side frame-time reduction, measured |
| 4.8 | Transform-only scene fast path (skip full reconciliation on transform revision) | 20k D3D12 mutation p50 4.309 ms pre-change; static 1.650 ms | Measured post-change mutation median 1.740 ms; add/remove and mesh change regression-tested. **Re-measured 2026-11-14 on the merged tree: 5-run median 1.650 ms — consistent; raw rows appended** |
| 4.9 | Ownership-keyed structural reconciliation | 3k D3D12 unique-mesh churn baseline median 3.175 ms | Owner-map median 1.633 ms (~48.6% lower); shared-mesh churn near noise. Re-measured 2026-11-14 on the merged tree with HostVisible mesh buffers: 2.425 ms median — flagged. **With the 4.1 placement arena (DeviceLocal mesh buffers, same day): 1.548 ms median — consistent with the original 1.633 claim**; mesh GPU-creation cost was the confound. Raw rows for both re-measurements appended to the JSONL |
| 4.6 | Per-subsystem RAM/VRAM budgeting + Black allocators | `GetProcessMemoryInfo`/PDH totals only | `BlackEngine_Diagnose()` proves budgets |
| 4.7 | Binary size / cold-init / build-time tracking in CI-style verification | ad-hoc measurements | Reproducible table per commit |

**Rule (non-negotiable):** "Refuse, don't fake" + "Verified, not promised". No optimization is claimed without a before/after measurement on the reference tier. A rewrite that cannot be measured does not merge.

## 5. AFTER THE BACKEND CAMPAIGN

- Asset import (first-party `.bsx` / OBJ loader) — prerequisite for Black-Mesh.
- Black-Mesh Spike A (cluster builder) → Spikes B–E → the ≥10M-triangle "holy crap" demo.
- Black Engine MCP server (every editor capability accessible to AI agents) — future requirement, not implemented.

---
*Owner: Contract Owner. Amend this file in the same commit as any status change. When in doubt: Article Zero, the Pillars, and the Verification Standard decide.*
