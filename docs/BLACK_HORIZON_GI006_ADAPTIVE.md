# GI006 phases E/F — v0.92 fixed and v0.93 adaptive live GI

## v0.92 recovery
Recovered existing four-slot FIFO, cached visibility, fused receiver packing and compact energy upload. Fixed parameter allocation failure to consume revision, cancel unsubmitted work and preserve old parameter resource. Scheduler 2000 revisions/26335 submissions/441 cancellations, zero errors; focused 6/6 CTest, rebuilt manifest and GPU oracle. Six post-fix full-table comparisons (450753 words each) exact, including nonuniform and restoration edits. Existing v92 720p native captures single/rapid both APIs: latency17 frames, Vulkan exact raster, DX12 2 RGB8 pixels differ by 1 from independent static half control. Readback-free fixed batch update 114->19 frame intervals, both APIs. Missing DX rapid benchmark recovered in separate v92_gi_fast_bench_resume directory; 19 frames, GPU median/p95/max5.49376/12.35072/12.709888 ms during build. Not sustained 120 FPS.

## v0.93 candidate
Added opt-in nativeGiLiveAdaptiveV1 (requires optimized trusted snapshot), manifest modes8 single/9 rapid, GiBudgetV1. Uses fresh completed frame timestamp serial, ignores duplicate/out-of-order/zero samples; budgets 32/64/128 lobes and 8192/16384/32768 receivers. >=7ms selects small, >5.5ms reduces large, <=4ms three distinct samples raises one tier; aligned fallback preserves contiguous ranges and tail coverage. Precreated immutable config pairs per tier; one batch per frame, four FIFO status slots, complete chart publication unchanged. No shader/receiver/sample changes. No hard realtime guarantee or dynamic scene support.

Release three targets built, focused CTest6/6, git diff check0. CPU1000 extra schedules/11435 adaptive ranges zero errors; existing scheduler2000/26335 zero errors. Native Vulkan/DX12 full-table exact vs fixed fast in 3 scenarios each, plus existing 6 fast-vs-slow exact; synthetic feedback 3/9ms. Real scene 2,579,954 tris/26,067 clusters/136 draws, 288 capture frames over four tracks. Single/rapid final latency VK34/28 frames, DX24/16; Vulkan exact RGB8, DX 2 pixels differ by one code from independent static control in each track. Stable final and pending ranges verified, no partial cache. Screenshot transfer timed out; automated comparisons passed, no visual inspection claim.

## Readback-free timing, stationary720p
Each mode 144 frames, 128 measured, 8 warmup/8 drain. Fixed modes6/7 vs adaptive8/9.
|API|Mode|Latency frames|GPU build median ms|p95 ms|max ms|GPU over8.33ms|CPU over8.33ms|
|---|---|---:|---:|---:|---:|---:|---:|
|VK|fixed single|19|6.094|6.704|19.149|1/19|2/19|
|VK|adaptive single|31|5.891|9.973|13.621|7/31|8/31|
|VK|fixed rapid|19|5.895|6.072|6.551|0/35|3/35|
|VK|adaptive rapid|19|4.806|9.455|9.536|12/35|13/35|
|DX|fixed single|19|5.346|5.479|5.506|0/19|2/19|
|DX|adaptive single|19|5.322|5.416|5.492|0/19|4/19|
|DX|fixed rapid|19|5.346|5.432|5.484|0/35|3/35|
|DX|adaptive rapid|25|7.577|8.358|9.093|4/41|5/41|

DX mode9 initial preflight83.28C rejected by existing 78C guard; reran alone after idle57.75C in separate output. Single runs, differing thermal/load states, no consistent improvement; adaptive stays default off. No commit/push or default promotion. Artifacts under project-horizon/cinematics/v93_gi_adaptive and analysis/v93_gi_adaptive_bench[_resume]. Benchmark and capture scripts accept output dirs/modes, retain strict original modes, permit prior valid publication before final rapid edit for adaptive mode.

Next: dedicated serial-matched GI GPU scope (exclude GI from PointShadow timing), range/tier diagnostics and base-frame vs marginal GI cost estimator; avoid oscillation from delayed whole-frame samples. Repeated thermal-stable A/B/B/A before any default promotion. Then temporal publication and dynamic geometry/moving lights. Full suite and 120FPS qualification outstanding.
