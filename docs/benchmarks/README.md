# Benchmark data — provenance and correctness

This directory holds the machine-readable benchmark logs for Black Engine.
Read this before citing any number. The house rule is **verified, not promised**;
this file records what is actually captured versus what is recorded only as a
human summary.

## Files

| File | What it contains | Status |
|---|---|---|
| `2026-11-14.jsonl` | Baseline (no `opt`) rows plus the **4.5 redundant-VB/IB-bind-skip** rows (`opt:"4.5-rebind-skip"`) on D3D12 and Vulkan at 20 000 instances. Rows end at `2026-11-14T09:01`. | Appended from real harness runs. `type":"bench"`. |
| `2026-11-13-vsync-throttled.jsonl` | Older rows captured while the compositor was vsync-throttled. | **Archived / historical.** Not comparable to the free-running baseline; kept for reference only. |
| `README.md` | This file. | — |

## Row schema (`2026-11-14.jsonl`)

One JSON object per line (UTF-8 with BOM). Fields:

- `type` — `"bench"`.
- `backend` — `d3d12`, `vulkan`, … (as selected by `BLACK_ENGINE_BACKEND`).
- `gpuHint` — `""` for discrete, `"igpu"` for the Intel integrated adapter.
- `adapter` / `surface` — human-readable adapter name and render size (`1280x720`).
- `vsync` — always `false` for these runs.
- `instances` — entity count (omitted on baseline clear-screen rows).
- `opt` — optimization label; **absent** on baseline rows, `4.5-rebind-skip` on the 4.5 rows.
- `warmupFrames` / `measuredFrames` — 120 / 600 in these runs.
- `cpuFrameMs` — `{ p50, p95, p99 }` in **milliseconds of CPU wall time**.
- `fpsEquivalent` — `1000 / p50`.
- `wallSeconds` — total measured wall time.
- `gpuPercentAvg` / `vramPeakMiB` — **0.0 / 0.0**: GPU counters are not read by the harness. GPU execution time is **not** measured.
- `ramPeakMiB` — peak process private-commit RAM.
- `timestamp` / `buildSeconds` / `binaryMiB` — run time, build duration, output size.

## What is NOT in the machine-readable log

The Phase B ledger in `BACKEND_OPEN_TASKS.md` §4 reports before/after numbers for:

- **4.8** transform-only scene fast path (D3D12 20k mutation p50 4.309 → 1.740 ms, ~59.6% lower),
- **4.9** owner-keyed structural reconciliation (D3D12 3k unique-mesh churn 3.175 → 1.633 ms, ~48.6% lower),
- **4.1** synchronous per-buffer staging (measured slower, reverted),
- scratch-capacity reuse (reverted, within noise).

**These rows were not appended to `2026-11-14.jsonl`.** The JSONL ends at 09:01 with
the 4.5 run. The 4.8/4.9/4.1 figures live only as the human-recorded summary in
`BACKEND_OPEN_TASKS.md` §4 (methodology: 5 alternating runs in isolated build trees,
CPU wall time only). Do **not** cite the ledger numbers as if raw per-frame JSONL
rows exist — they do not yet.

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
