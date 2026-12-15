# BVG renderer repair V28 - 2026-12-04

Offline sparse GI queue feasibility study using six V27 diagnostic captures. All archived trace SHA-256 values match the passing V27 audit reports. No native renderer change.

| Fine cache view | queued pixels | node slots raster proxy | row-major compact | ideal sorted lower bound | triangle slot ratio compact/raster |
|---|---:|---:|---:|---:|---:|
| main1080 |139358|60797312|64088608|32190208|0.8281|
| side720 |41598|23372608|21145888|8975072|0.6786|
| close720 |49168|34142560|35022560|16957024|0.7657|

The queue contains 6.72%, 4.51%, 5.34% of pixels, respectively; indices alone use 557432,166392,196672 bytes (worst-case allocation 8294400/3686400 bytes). The naive row-major compact queue increases the modeled node slots by 5.41% and 2.58% at main/close, decreases them by 9.53% on side. Reference cache ratios .9985/.8693/.9833. Triangle proxy improves in all views but is not additive with node cost.

The slot metric is 32 times the maximum count in a modeled group; raster uses 8x4 screen tiles, compact uses row-major groups of 32. Edge groups are padded. Ideal ordering by actual post-traversal workload is an oracle, not a practical scheduler. No actual subgroup utilization, timing, occupancy, register pressure, memory stalls or queue construction costs measured. ncu/nsys were not found on PATH; availability elsewhere is unverified. A naive queue should not be promoted based on sparsity alone. Next: test inexpensive pre-traversal classification (cell/cache class and ray demand) against this oracle, then consider native compute prototype with strict HDR equality and controlled timing.

Tools: bvg_queue_workload.py, test_bvg_queue_workload.py. Four new unit tests pass; six archived traces evaluated. Evidence: artifacts/visual_guardian/v28_queue_workload.json. No baseline promotion, threshold changes, dependency additions or commit/push.
