# Black Engine — current status

**Snapshot:** 2026-11-14. This is the concise current implementation snapshot. The detailed CPU optimization ledger is [`BACKEND_OPEN_TASKS.md`](BACKEND_OPEN_TASKS.md); chronological history remains in dated handoffs and briefings. Do not treat those older snapshots as the current state.

## Verified implementation

- Windows C++23/CMake engine with `black::Renderer`, validated CPU scene/mesh model, generation-checked handles, transform-only scene refresh, and fence-tagged deferred retirement on the verified native paths.
- **RHI contract v1.7** ([`RHI_CONTRACT.md`](RHI_CONTRACT.md); v1.6 was a documentation clarification; v1.7 lifts the upload-heap-only v1 limit on D3D12 — device-local buffers via a batched staging ring, pixel-verified but measured slower than HostVisible, so not the default residency): backend implementations exist for Direct3D 12/11/9, Vulkan, OpenGL, WebGL 2/1, and WebGPU. OpenGL ES is the remaining registered family without an implementation. D3D10-class hardware uses the D3D11 feature-level fallback; it is not a separate D3D10 runtime backend. WebGL/WebGPU builds are browser/WASM targets, not native Windows devices.
- **Native backends:**
  - **Direct3D 12** — founding renderer path; user-verified native scene.
  - **Direct3D 11** — explicit fallback generation, feature-level 11_1→10_0 cascade with tier reporting.
  - **Direct3D 9** — Minimal reduced path with documented 16-bit index restrictions.
  - **Vulkan** — dynamically loaded Vulkan 1.3 path with dynamic rendering.
  - **OpenGL** — WGL path, driver-compiled GLSL and reported context tier.
- **Browser/WASM backends:** WebGL 2.0, WebGL 1.0, and WebGPU use the first-party WASM/browser integration. WebGPU uses a first-party C ABI and JS-library shim; no third-party runtime is bundled.
- Scene revisions classify structural, mesh, and transform changes. Transform-only changes refresh cached transforms without full reconciliation; structural changes use owner-identity mesh caching and fence-safe retirement.
- **Renderer mesh buffers are DeviceLocal on D3D12 and Vulkan** (contract v1.7 placement slabs / sub-allocated slabs + staging ring, frame-level validated 2026-11-14); every other backend keeps explicit HostVisible because it would silently downgrade — an honest per-backend choice, not a blanket switch.
- Per-process diagnostics expose RAM and, where available, process-filtered GPU utilization/VRAM. These counters are not GPU execution-time measurements.

## Verification snapshot

Latest verification on 2026-11-14 (after building both configs): **19 CTest tests registered; 18 enabled passed; `rhi_vulkan_igpu` disabled** because of a documented Intel Vulkan driver crash. Release reports `100% tests passed, 0 tests failed out of 18`; the new `renderer_scene` and `bsx_asset` suites are included. D3D12 and Vulkan reference-triangle pixel checks passed (centroid 110,119,119; clear corner 5,8,13). Other backend and browser verification scope is distinguished below; functional verification is not a general performance guarantee.

| Backend | Automated evidence | Visual/user status |
|---|---|---|
| Direct3D 12 | Native 30-frame suite and pixel assertions; Release suite passed | Native demo user-verified in earlier handoff |
| Direct3D 11 | Native 30-frame suite and pixel assertions | Director demo pass remains open |
| Direct3D 9 | Native 30-frame suite and pixel assertions; Intel UHD noted in earlier evidence | Director demo pass remains open |
| Vulkan | Native 30-frame suite and pixel assertions on RTX 4060 | Native path verified; long benchmark process has intermittently crashed |
| OpenGL | Native suite and pixel assertions | User-verified in earlier handoff |
| WebGL 2.0 | Headless browser pixel verification | Browser pass recorded in earlier handoff |
| WebGL 1.0 | Headless CDP pixel verification | Director browser pass remains open |
| WebGPU | Headless CDP pixel verification | Director browser pass recorded in earlier handoff |
| OpenGL ES | No backend implementation; Android/device verification pending | Open |

## Performance status and limits

- The formal benchmark in `tools/benchmark/bench.cpp` reports CPU wall time around rendering, total update-plus-render time, process CPU, process RAM, and GPU-counter availability. It supports static, transform mutation, unique-mesh, and structural churn/replacement workloads. GPU counters may be unavailable; no GPU time is inferred from CPU timings.
- **4.5 redundant consecutive VB/IB bind skip:** merged with mixed evidence at a 20k shared-mesh workload; Vulkan looked better, while D3D12’s change was near measured noise. The workload is a best case for repeated binds.
- **4.8 transform-only scene fast path:** D3D12 20k transform-mutation median p50 moved from 4.309 ms to 1.740 ms (~59.6% lower); post-change static median was 1.650 ms. RAM stayed in the same broad range, process CPU averaged about 1.05 cores, and GPU counters were unavailable. Vulkan 5k cross-check showed only ~3% mutation overhead (within noise); a later Vulkan benchmark run crashed, so no strong Vulkan performance claim is made.
- **4.9 owner-keyed structural reconciliation:** isolated D3D12 A/B at 3k unique-mesh add/remove churn moved median p50 from 3.175 ms to 1.633 ms (~48.6% lower). Shared-mesh churn was near noise. A 2026-11-14 re-run on the merged tree measured 2.425 ms median — higher than the recorded 1.633; discrepancy flagged for re-verification. No GPU-time claim; see the ledger and `docs/benchmarks/README.md` (raw after-side rows for 4.8/4.9 are now appended; 4.8 re-measured at 1.650 ms, consistent).
- **Wave 1–3 Optimization Pass (2026-11-14, verified on RTX 4060):**
  - **SoA `Scene` + $O(\text{dirty})$ transform refresh (`4.15`, `4.16`) + `FrameArena` (`4.6a`) + Auto-Instancing + Persistent Mapped Ring (`4.13`):** 20,000 cubes now render in **1 instanced draw call** with in-place 64-byte `UpdateBuffer` patching for dirty transforms. D3D12 20k `shared-static` p50 dropped **1.650 → 0.657 ms** (~1,521 FPS CPU ceiling) and 20k `transform-mutation` dropped **4.309 → 0.655 ms** (−84.8%, ~1,527 FPS, 0.39 CPU cores, **20.8 MiB VRAM**); Vulkan 20k `transform-mutation` dropped to **0.643 ms** (~1,556 FPS) while reducing steady-state process RAM from **1,122 MiB → 395 MiB** (−727 MiB).
  - **Sub-100 ms Cold Boot Prep (`4.10`), Disk PSO Cache (`4.11`), Memory-Mapped `.bsx` (`4.12`), DXGI VRAM Budget Listener (`4.6b`), and Automated Telemetry (`4.7`):** Release `black_engine.exe` links with `/GL /LTCG /OPT:REF /OPT:ICF` and `/DELAYLOAD` (**0.28 MiB** binary); `ID3D12PipelineLibrary` and `VkPipelineCache` persist under `%LOCALAPPDATA%\BlackEngine\pso_cache\`; `MappedBsxAsset` (`engine/bsx_asset.{h,cpp}`) memory-maps zero-parse `.bsx` binaries (`bsx_asset` CTest passing, **18/18 enabled CTest green**); `DxgiVramWatcher` tracks `IDXGIAdapter3` budget & pressure warnings live.
- Hardware tested for these figures is primarily the RTX 4060 Laptop GPU; some Intel UHD functional tests are recorded. GTX 1650, AMD, Linux Vulkan, broad device coverage, and GPU timestamp performance remain unverified.

## Remaining major work

See [`BACKEND_OPEN_TASKS.md`](BACKEND_OPEN_TASKS.md) for the live optimization ledger. Remaining work includes:
- **Backend & RHI completion:** unblocking Vulkan device-local placement slabs (`4.1b`), OpenGL ES, remaining Director demo passes (D3D11, D3D9, WebGL 1.0), and broader hardware verification (GTX 1650, AMD, Linux Vulkan, GPU timestamps).
- **Sub-100 ms cold boot & zero-parse pipeline (`4.10`–`4.12`):** zero static C++ constructors before `main()`, `/LTCG /OPT:REF /OPT:ICF`, `/DELAYLOAD` RHI backends overlapped with Win32 `HWND` creation, disk-serialized binary PSO cache (`ID3D12PipelineLibrary` / `VkPipelineCache`), and memory-mapped `.bsx` structs (`MapViewOfFile` + `PrefetchVirtualMemory`).
- **CPU/GPU draw & scene scaling (`4.13`–`4.16`, `4.2`–`4.4`):** auto-instancing + `ExecuteIndirect` / `vkCmdDrawIndexedIndirect`, Tier 5 bindless descriptor indexing, SoA `Scene` storage without per-frame `shared_ptr` ref-counting, dirty-bitset $O(\text{dirty})$ transform refresh, frame-graph barrier scheduling, command reuse, and async DMA copy queues (`4.3a`).
- **4 GB VRAM & bandwidth survival (`4.2a`, `4.6a`–`4.6b`, `4.17`–`4.18`):** frame-graph transient render-target aliasing (`CreatePlacedResource` + `AliasingBarrier`), `VirtualAlloc` reserve/commit pools + per-frame linear bump arena, DXGI `RegisterVideoMemoryBudgetChangeNotificationEvent` pressure listener, packed 16-bit/10-10-10-2 vertex formats, and Early-Z front-to-back opaque sorting.
- **Crown systems & tooling:** Black-Mesh research/integration, Black-Horizon GI, reproducible cold-start/build metrics (`4.7`), and the future MCP editor-control surface. Black-Mesh and Black-Horizon are project goals/research directions, not shipped production systems.

## Project-wide requirement

Future editor capabilities must be controllable and inspectable through MCP; the server is a roadmap task, not implemented. Article Zero remains: no third-party runtime code—platform APIs only. See [`MASTER_PLAN.md`](MASTER_PLAN.md) and [`RHI_CONTRACT.md`](RHI_CONTRACT.md).
