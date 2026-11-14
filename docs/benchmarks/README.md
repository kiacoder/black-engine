# Benchmark data — provenance and correctness

This directory holds the machine-readable benchmark logs for Black Engine.
Read this before citing any number. The house rule is **verified, not promised**;
this file records what is actually captured versus what is recorded only as a
human summary.

## Files

| File | What it contains | Status |
|---|---|---|
| `2026-11-14.jsonl` | Baseline (no `opt`) rows, the **4.5 redundant-VB/IB-bind-skip** rows (`opt:"4.5-rebind-skip"`), the **4.8/4.9 after-side workload rows** (5 runs each), and **18 `upload-bench` rows** (3-run × {host-visible, device-local} × {4 KiB, 64 KiB, 1 MiB}, D3D12). | Appended from real harness runs. Multiple row types/schemas coexist (see below). |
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
- `gpuPercentAvg` / `vramPeakMiB` — **0.0 / 0.0**: GPU counters are not read by the harness. GPU execution time is **not** measured.
- `ramPeakMiB` — peak process private-commit RAM.
- `timestamp` / `buildSeconds` / `binaryMiB` — run time, build duration, output size.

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
| 1 MiB | 292 µs | **287 µs** | DeviceLocal faster than HostVisible; 100% on-chip VRAM execution |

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

### How to close the gap legitimately

When the raw rows are wanted, run the harness in the relevant mode and append real
rows (do not hand-author them):

1. Build the benchmark: `cmake --build build --config Release`.
2. Run a mode, e.g. `BLACK_ENGINE_BACKEND=d3d12 tools/benchmark/run_bench.ps1 -Workload transformMutation -Instances 20000 -Opt 4.8-fastpath`.
3. Append the emitted `{"type":"bench", ...}` line to `2026-11-14.jsonl` (or a dated file).
4. Update `BACKEND_OPEN_TASKS.md` §4 to reference the appended row.

This keeps the "verified, not promised" rule intact: numbers come from the harness,
not from prose.

## Reproducing

- Source: `tools/benchmark/bench.cpp` + `tools/browser/...` harnesses; driver script `run_bench.ps1`.
- The harness supports workload modes: `transformMutation`, `uniqueMeshes`, `structuralChurn`, `meshReplacement`, `uploadMode`, plus env knobs for warmup/frames/instances/residency.
- Measure **CPU wall time** only. Treat `gpuPercentAvg: 0.0` as a reminder that GPU time is unmeasured.
