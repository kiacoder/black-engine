# Benchmark data — provenance and correctness

## Choosing the right measurement

| Question | Data and calculation |
| --- | --- |
| Did the CPU submission cost change? | In [Wave 1](2026-11-14-wave1-review.jsonl), group by backend and workload. Take the median of five run-level `cpuRenderMs.p50` values. Historical percentage change uses the historical point as denominator. |
| What did GPU timestamps cover? | Use the final [D3D12](2026-11-15-final-paired-d3d12.jsonl) and [Vulkan](2026-11-15-final-paired-vulkan.jsonl) logs. Each of the 12 runs has 600 measured timestamps. Average the three run-level medians per backend and mode. |
| Can I pool the earlier paired rows? | Keep them separate. The [preliminary D3D12](2026-11-15-release-paired-20k-d3d12.jsonl) sample counts range from 493 to 545. The [preliminary Vulkan](2026-11-15-release-paired-20k-vulkan.jsonl) rows have 599 each. |

Read the files as UTF-8 with optional BOM. A run-level median cannot recover the distribution of its 600 underlying frame times. For example, averaging the three final Vulkan graph medians gives 0.2867 ms of GPU frame time. That number is neither a pooled p50 nor a presentation interval.

## Project Horizon cumulus evidence (2026-12-20)

The matched clear/0 s/60 s frames qualify visual behavior on NVIDIA Vulkan, not performance or Direct3D 12. The local demo capture directory contains PPMs and boot logs. Historical timing rows were not updated with these captures.

[Findings and fixture scope](../PROJECT_HORIZON_FINDINGS.md)

## Historical checkpoint — 2026-11-29

Project Horizon v0.23 submission counts and image comparisons: [findings](../PROJECT_HORIZON_FINDINGS.md). Raw local engine.log and frame.png files live under artifacts/project-horizon/captures; these are not calibrated performance logs. Existing dated raw benchmark data is untouched.

---

## Historical material (retained; not current status)

This directory holds the machine-readable benchmark logs for Black Engine.
Read this before citing any number. The house rule is **verified, not promised**;
this file records what is actually captured versus what is recorded only as a
human summary.

## Files

| File | What it contains | Status |
|---|---|---|
| `2026-11-14.jsonl` | Baseline (no `opt`) rows, the **4.5 redundant-VB/IB-bind-skip** rows (`opt:"4.5-rebind-skip"`), the **4.8/4.9 after-side workload rows** (5 runs each), and **18 `upload-bench` rows** (3-run × {host-visible, device-local} × {4 KiB, 64 KiB, 1 MiB}, D3D12). | Historical measurement ledger; 114 records at the Wave 1 review snapshot. |
| `2026-11-14-wave1-review.jsonl` | 20 new `bench` rows: 5 runs × {D3D12, Vulkan} × {20k shared-static, 20k transform-mutation}; 120 warmup + 600 measured frames per run. | Fresh Wave 1 hardening review data; deliberately separate from the historical ledger. |
| 2026-11-15-final-paired-d3d12.jsonl | 6 Release runs: 3 alternating direct/graph pairs, 20k shared-static instances, 120 warmup + exactly 600 measured frames/run; CPU and native GPU timestamp metrics with submission-serial boundaries and a two-slot drain. | Fresh D3D12 paired frame-graph closure campaign. |
| 2026-11-15-final-paired-vulkan.jsonl | Same paired methodology and workload for Vulkan. | Fresh Vulkan paired frame-graph closure campaign. |
| 2026-11-16-black-mesh-spike-b-audit.txt | Full Release Spike-B hierarchy benchmark output: 3 run blocks × 3 warmups + 15 measured rounds, all five fanouts in each round, 45 measured observations per fanout, raw samples plus logical/reserved memory summaries. | CPU-only hierarchy-build microbenchmark; p50/max are per-fanout summaries, not GPU or renderer performance. |
| 2026-11-16-black-mesh-spike-c-cpu.txt | Raw Release CPU flat-versus-hierarchy reference culling capture for the formal Spike C fixture. | CPU reference timings; workload-specific and not a GPU culling speedup. |
| 2026-11-16-black-mesh-spike-c-gpu-d3d12.txt | Raw Release D3D12 hierarchy-culling GPU timestamp and fanout sweep on the RTX 4060 Laptop GPU. | Absolute compute/GPU-frame intervals; no matched no-culling baseline. |
| 2026-11-16-black-mesh-spike-c-gpu-vulkan.txt | Raw Release Vulkan hierarchy-culling GPU timestamp and fanout sweep on the RTX 4060 Laptop GPU. | Absolute compute/GPU-frame intervals; no matched no-culling baseline. |
| 2026-11-15-release-paired-20k-d3d12.jsonl | Earlier preliminary Release campaign; sample accounting predates the strict warmup/measured serial-window filter and exact-count assertion. | Superseded by final-paired-d3d12.jsonl; retained as historical raw evidence. |
| 2026-11-15-release-paired-20k-vulkan.jsonl | Earlier preliminary Release campaign with the same pre-correction sample accounting. | Superseded by final-paired-vulkan.jsonl; retained as historical raw evidence. |
| `2026-11-13-vsync-throttled.jsonl` | Older rows captured while the compositor was vsync-throttled. | **Archived / historical.** Not comparable to the free-running baseline; kept for reference only. |
| `README.md` | This file. | — |

## Row schemas (`2026-11-14.jsonl`)

**Two bench-row schemas plus a third row type coexist.** Baseline/4.5 rows (pre-workload
harness) use `cpuFrameMs`; workload-mode rows (4.8/4.9 after-side) use `cpuRenderMs` +
`cpuTotalMs` plus the extra fields below; upload rows are `"type":"upload-bench"` with
`residency`, `uploadMode` (`per-create` vs `batched-ring`), `bytesPerUpload`,
`iterations`, `totalMs`, `usPerUpload`. Do not compare across schemas without checking
field names.

One JSON object per line (UTF-8 with BOM). Fields:

- `type` — `"bench"`.
- `backend` — `d3d12`, `vulkan`, … (as selected by `BLACK_ENGINE_BACKEND`).
- `gpuHint` — `""` for discrete, `"igpu"` for the Intel integrated adapter.
- `adapter` / `surface` — human-readable adapter name and render size (`1280x720`).
- `vsync` — always `false` for these runs.
- `instances` — entity count (omitted on baseline clear-screen rows).
- `opt` — optimization label; **absent** on baseline rows, `4.5-rebind-skip` / `4.8-fastpath-after` / `4.9-ownermap-after` on optimization rows.
- `warmupFrames` / `measuredFrames` — 120 / 600 in these runs.
- `cpuFrameMs` — `{ p50, p95, p99 }` in **milliseconds of CPU wall time** (baseline/4.5 rows).
- `cpuRenderMs` / `cpuTotalMs` — same shape, on workload rows (render-only and update-plus-render).
- `workload` — workload-mode rows only: `transform-mutation`, `structural-churn-unique`, …
- `processCpuPercent` / `processCpuCores` / `ramPrivate*` / `ramWorkingSet*` — workload rows only.
- `fpsEquivalent` — `1000 / p50`.
- `wallSeconds` — total measured wall time.
- gpuPercentAvg / vramPeakMiB — 0.0 / 0.0 in this harness: hardware utilization/peak counters are not read. New D3D12/Vulkan rows separately include gpuTimestampAvailable, gpuTimestampSamples, and gpuFrameMs:{p50,p95,p99} from native GPU timestamp queries. These are elapsed GPU command-list intervals, not utilization or whole-application frame time. Legacy/browser backends omit or report unavailable.
- `ramPeakMiB` — peak process private-commit RAM.
- Renderer diagnostics on newer rows: `rendererFrameSerial`; `lastFrameDirectDrawCalls`, `lastFrameInstancedDrawCalls`, `lastFrameInstancesSubmitted`, and `lastFrameBufferUpdateBytes` describe the final measured frame; `totalSceneReconciliations` and `totalTransformRefreshes` are cumulative renderer counters; `lastFrameArenaUsedBytes`, `frameArenaCapacityBytes`, and `frameArenaHighWaterBytes` describe the frame arena.
- `timestamp` / `buildSeconds` / `binaryMiB` — run time, build duration, output size.

The renderer counters are CPU-side submission/update diagnostics. They are not GPU timestamps. Native GPU timestamp metrics are separate fields harvested only after the corresponding submission fence completes; the serial field ensures the benchmark does not count stale repeated results. Older rows predate these fields and legitimately omit them.

## What is NOT in the machine-readable log

- **Before-side rows for 4.8/4.9.** The pre-change harness (commit `ab393a8`) predates
  the workload modes entirely — it exposes only `BLACK_ENGINE_BENCH_LABEL` and
  `BLACK_ENGINE_BENCH_INSTANCES` (`git show ab393a8:tools/benchmark/bench.cpp`), so the
  "before" side of the A/B cannot be regenerated as harness rows. The original A/B
  numbers live only as the human-recorded summary in `BACKEND_OPEN_TASKS.md` §4
  (methodology: 5 alternating runs in isolated build trees, CPU wall time only).
- **The archived per-buffer synchronous staging experiment rows** (586 µs vs 130 µs etc.)
  were measured in a temporary tree that was reverted; the iteration-2/3 `upload-bench`
  rows below supersede them as machine-readable evidence.

### Re-measurement on the merged tree (2026-11-14 afternoon, 5 runs each, D3D12)

- **4.8 transform-mutation 20k: median p50 1.650 ms** (`cpuTotalMs`) — consistent with
  the recorded 1.740 ms; the fast path reproduces. Raw rows appended.
- **4.9 structural-churn-unique 3k: median p50 2.425 ms** — **higher than the recorded
  1.633 ms**. The workload measures whole-frame p50 including one add/remove pair per
  frame; the original A/B's exact scoping could not be reconstructed. **Discrepancy
  flagged for re-verification — do not cite 1.633 ms without this caveat.** Raw rows
  appended either way; both figures are real measurements.

### 4.1 upload A/B (2026-11-14, 30 raw rows, D3D12, 30-upload batches)

HostVisible methodology is unchanged from the archived experiment rows (create+destroy
per iteration, no submit). DeviceLocal rows use the batched staging ring; two device-local
mechanisms were measured — committed default-heap resources (iteration 2, first 18 rows)
and placed resources in one pre-created heap (iteration 3, final 12 rows). The committed
medians are paired with a 3-run set; the arena medians with the 2 fresh HostVisible
controls from the same session window.

| Size | HostVisible (controls) | DeviceLocal committed (iter 2) | DeviceLocal arena (iter 3) | Verdict |
|---|---:|---:|---:|---|
| 4 KiB | 142 µs | 275 µs | **47 µs** | arena 3.0× faster than HostVisible |
| 64 KiB | 155 µs | 408 µs | **49 µs** | arena 3.2× faster |
| 1 MiB | 349 µs | 451 µs | **166 µs** | arena 2.1× faster |

Committed resources were **slower** than HostVisible at every size (resource-creation
bound); the placement arena is **faster at every size**. Full iteration history and the
frame-level-validation caveat: `BACKEND_OPEN_TASKS.md` §4 (4.1 iterations 2–3).

### Vulkan 4.1 upload A/B (2026-11-14, 18 raw rows, 30-upload batches)

Vulkan device-local staging operates via sub-allocated 64 MiB device-local slabs and a 64 MiB host-visible staging ring. The previous barrier crash (`vkCmdPipelineBarrier_` segfault at command buffer start) was resolved (`encoderSlot_ = slot` ordering fix). 18 raw rows appended to `2026-11-14.jsonl` (3 runs each for 4 KiB, 64 KiB, 1 MiB):

| Size | HostVisible median | DeviceLocal batched ring | Verdict |
|---|---:|---:|---|
| 4 KiB | 118 µs | 157 µs | DeviceLocal within ~39 µs; keeps GPU bus free during render |
| 64 KiB | 117 µs | 165 µs | DeviceLocal within ~48 µs |
| 1 MiB | 292 µs | **287 µs** | DeviceLocal slightly faster in this CPU-side upload benchmark |

Frame-level validation on Vulkan: 20k shared-static runs at p50 1.362 ms (~734 fps), 20k transform-mutation at p50 1.472 ms (~679 fps), and 3k unique churn at p50 1.275 ms (~785 fps). All 17 automated tests pass in both Debug and Release. DeviceLocal is enabled as default for Vulkan in `engine/renderer.cpp`.

### 4.1 frame-level validation (2026-11-14, 24 raw rows, D3D12, 3 runs × 3 workloads)

The live renderer's mesh buffers (label `4.1-frame-*`): HostVisible baseline vs the
final sub-allocated slab arena. Static/mutation deltas are within session noise; churn
wins big because mesh GPU creation is far cheaper through the arena.

| Workload | HostVisible median p50 | Arena slabs median p50 | Delta |
|---|---:|---:|---:|
| shared-static 20k | 1.613 ms | 1.704 ms | +5.6% (noise) |
| transform-mutation 20k | 1.706 ms | 1.757 ms | +3.0% (noise) |
| structural-churn-unique 3k | 2.143 ms | 1.548 ms | **−27.8%** |

All churn runs completed 600/600 frames with the arena (the 64 KiB-per-buffer variant
had exhausted honestly at scene creation). Note: with the arena, churn lands at
1.548 ms — consistent with the original 4.9 claim of 1.633 ms; the earlier 2.425 ms
re-measurement was HostVisible mesh-creation cost, now explained. Verdict: the renderer
keeps DeviceLocal on D3D12.

### Wave 1 RHI/renderer hardening (2026-11-14, RTX 4060, 20k instances)

The separate `2026-11-14-wave1-review.jsonl` contains **20 real harness rows**:
5 runs for each backend/workload pair, 120 warmup frames and 600 measured frames
per run, 1280×720, VSync off. Values below are the median of the five run-level
`cpuRenderMs.p50` values; ranges show the minimum and maximum of those five p50s. The signed delta uses the historical point as denominator: (current / historical - 1) x 100; positive means longer CPU render time.

| Backend | Workload | Current median p50 (range) | Historical Wave 3 p50 (single row) | Raw delta vs historical point |
|---|---|---:|---:|---:|
| D3D12 | shared-static | **0.814 ms** (0.676–1.315) | 0.657 ms | +23.9% |
| D3D12 | transform-mutation | **0.601 ms** (0.587–0.910) | 0.655 ms | −8.2% |
| Vulkan | shared-static | **0.677 ms** (0.627–1.588) | 0.760 ms | −10.9% |
| Vulkan | transform-mutation | **0.715 ms** (0.653–1.348) | 0.643 ms | +11.2% |

The final measured frame in every row reports one instanced draw and 20,000 submitted
instances. Transform-mutation rows report exactly 64 buffer-update bytes on the final
frame; static rows report zero. The mutation rows also report 600 transform refreshes
and one scene reconciliation.

**Interpretation:** this is a fresh five-run measurement of the current hardening
worktree, compared with single historical Wave 3 rows—not a paired, same-session A/B.
The current results are mixed and have substantial run-to-run/p95 variability. Do not
claim a new Wave 1 performance win or loss from this comparison. All timings are CPU
wall time only; this describes the historical 2026-11-14 CPU-only review. Native GPU timestamp measurements were added later and are reported in the final paired Release campaign below.

#### Wave 2 closure paired Release A/B (2026-11-15, 20k shared-static instances)

Methodology: Release build; 3 alternating pairs per backend (direct→graph, graph→direct, direct→graph); 120 warmup + 600 measured frames per run; 1280×720; VSync off; 20,000 shared-static entities. Each JSONL contains six machine-emitted records. GPU p50/p95/p99 come from native timestamp query pairs and only completed serials in the measured submission window are counted. The benchmark excludes all warmup serials, drains both in-flight slots after measurement, deduplicates serials, and fails unless exactly 600 GPU samples are collected per run.

| Backend | Mode | CPU render p50 average | GPU frame p50 average | GPU samples | DXGI process VRAM avg | Transient bytes |
|---|---|---:|---:|---:|---:|---:|
| D3D12 | Direct | 0.6063 ms | 0.1163 ms | 1,800 | 20.8 MiB | 0 |
| D3D12 | Frame graph | 0.5883 ms | 0.1250 ms | 1,800 | 20.8 MiB | 11,796,480 |
| Vulkan | Direct | 0.6640 ms | 0.2780 ms | 1,800 | 20.4 MiB | 0 |
| Vulkan | Frame graph | 0.6457 ms | 0.2867 ms | 1,800 | 20.4 MiB | 11,796,480 |

**Interpretation:** GPU p50 increased 7.5% for D3D12 and 3.1% for Vulkan in graph mode. CPU p50 was 3.0% lower on D3D12 and 2.8% lower on Vulkan; these small CPU differences are within run-to-run noise. The graph path adds an offscreen copy and is not currently a GPU-performance optimization; both native backends are slower on GPU p50 in this test. DXGI process-memory samples did not resolve a meaningful change; do not claim VRAM savings. Physical aliasing is functionally proven by a separate two-resource native test, but the renderer's current graph contains only one transient color target, so no production-path alias saving is measured.

Native timestamp implementation: D3D12 timestamp query heap + ResolveQueryData/readback; Vulkan per-frame query pool + timestampPeriod conversion. Both harvest only after the submission fence completes. The separate gpuPercentAvg/vramPeakMiB fields remain zero because hardware utilization counters are not queried.

## How to close the gap legitimately

When the raw rows are wanted, run the harness in the relevant mode and append real
rows (do not hand-author them):

1. Build the benchmark: `cmake --build build --config Release`.
2. Run a mode, e.g. `BLACK_ENGINE_BACKEND=d3d12 tools/benchmark/run_bench.ps1 -Workload transformMutation -Instances 20000 -Opt 4.8-fastpath`.
3. Append the emitted `{"type":"bench", ...}` line to `2026-11-14.jsonl` (or a dated file).
4. Link the dated raw row from the current [Black Forge task roadmap](../BLACK_FORGE_TASK_ROADMAP.md) and, when suitable for public reporting, the [benchmark register](../PUBLIC_BENCHMARKS.md). The older `BACKEND_OPEN_TASKS.md` §4 retains its dated measurements.

This keeps the "verified, not promised" rule intact: numbers come from the harness,
not from prose.

## Reproducing

- Source: `tools/benchmark/bench.cpp` + `tools/browser/...` harnesses; driver script `run_bench.ps1`.
- The harness supports workload modes: `transformMutation`, `uniqueMeshes`, `structuralChurn`, `meshReplacement`, `uploadMode`, plus env knobs for warmup/frames/instances/residency.
- Measure **CPU wall time** only. Treat `gpuPercentAvg: 0.0` as a reminder that GPU time is unmeasured.

## Wave 2 — offscreen frame-graph A/B (2026-11-15)

Raw harness rows: `2026-11-15-wave2-offscreen.jsonl`. Release, RTX 4060 laptop, 1280×720, VSync off, 20,000 shared-static instances, 120 warmup + 300 measured frames, three runs per backend/mode. `BLACK_ENGINE_FRAME_GRAPH=1` uses the two-pass offscreen scene/copy-composite graph; `=0` uses the direct swap-chain render path and skips graph compilation.

| Backend | Direct median p50 | Offscreen median p50 | Direct median p95 | Offscreen median p95 |
|---|---:|---:|---:|---:|
| D3D12 | 0.576 ms | 0.616 ms | 0.758 ms | 0.801 ms |
| Vulkan | 0.629 ms | 0.638 ms | 0.815 ms | 0.849 ms |

Historical 2-cube CPU-only offscreen comparison: p50 CPU cost was +6.9% on D3D12 and +1.4% on Vulkan. Do not claim a performance win; p95/p99 tails remain noisy. GPU timestamps were not yet instrumented for this historical row; the final paired 20k campaign below supersedes it for current paired CPU/GPU comparison.

DXGI process dedicated-memory samples were stable across both modes: 20.8 MiB D3D12, 20.4 MiB Vulkan. Native API allocation requirements for the three offscreen RGBA8 images total 11,796,480 bytes (11.25 MiB): 3,932,160 bytes/image; D3D12 alignment 64 KiB, Vulkan alignment 1 KiB. This is a three-image ring, not shared-heap aliasing; no net VRAM savings are claimed.

## 2D physics follow-up (2026-12-17)

The four-crate [rotating contacts experiment](../2d/rigid_contacts2d.md) compares 1/2/4 substeps using matching configured iteration budgets, not equal timing. Treat it as a local microbenchmark, not hardware qualification.

## Native interchange lessons and reusable qualification (2026-12-22)

Native asset acceptance uses independent geometry oracles, actual matched CPU/GPU captures and bounded resource stress. Batch 10 final archive 58/58; 32-actor Scene PBR proof on RTX 4060. Keep host submission, wall time including readback, logical resident memory, numerical error and pixel parity separate.

[Engineering retrospective](../BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../BLACK_ASSET_INTERCHANGE_BATCH_10.md)
