# BVG renderer repair V27 - 2026-12-03

## Actual diagnostic traversal telemetry
New optional --traversal-telemetry with --fallback-fine on/reference and --capture-only. Instrumented resolve shader writes integer-exact RGBA32F counters to traversal.raw instead of normal plane3.raw. Counters separate full and cached node visits, total triangle tests, attempted segments, full-BVH calls, blocked/exhausted states, certificates and GI path. Runner marks TRAVERSAL_TELEMETRY and excludes normal quality gating. Other downstream image buffers are diagnostic only. This shader is not a timing or visual candidate; compiler scheduling and register use differ from production.

| Diagnostic counter | main1080 reference | main1080 fine | side720 reference | side720 fine | close720 reference | close720 fine |
|---|---:|---:|---:|---:|---:|---:|
| Regional fallback pixels |139358|139358|41598|41598|49168|49168|
| Full BVH node visits |15715009|15715009|3217640|3217640|8218608|8218608|
| Cached node visits |21754329|16429568|7383041|5710237|10866414|8695127|
| Triangle tests |8128415|7902277|2445830|2375785|3628421|3557072|
| Attempted segments |1013955|1013955|294622|294622|359039|359039|
| Full BVH calls |76251|76251|16025|16025|36860|36860|
| Exhausted segments |0|0|0|0|0|0|
| Blocked segments |586476|586476|170527|170527|213659|213659|

Three matched native telemetry pairs pass: path, calls, full calls, exhausted, blocked and certified counts exact per pixel, no increased node/triangle counts, ten inputs exact to archived normal captures. At main1080 fine reduces cached node visits 24.48%, total node visits 14.21%, triangle tests 2.78%. Full-BVH accounts for 41.94% of original node visits. 8x4 screen tile max-normalized node workload proxy main .5453->.5287, side .4079->.3820, close .5076->.4954. This is spatial imbalance, not hardware lane utilization or measured occupancy. No observed exhaustion does not establish safety for all poses.

## Budget-bounded sentinel replacement
New BFS1 offline cache for GIW8 full-BVH sentinel cells. Conservative FP64 swept padded subcell AABB/probe domain bounds original traversal visits and triangle tests across all eight rays. Only whole cells whose summed original bounds fit 8192 node and 8192 triangle budgets are admitted. Sorted source leaf lists retain original intersection order. Trusted offline proof data, exact source fingerprint, canonical mapping, leaf validity and whole-cell bounds checked at runtime; validator does not independently prove swept geometry coverage. Original field and chart bytes unchanged.

Initial bake admits 264/294 cells, 377 sentinel rays, 1,452,324 bytes. 30 rejected cells retain full traversal. Independent sampled full BVH oracle: 27144 segments, 17956 blocked, no visibility/triangle-count mismatch or budget-bound violation. Original report marked 14030 slower samples as mismatches; classified report distinguishes performance from correctness. Total node visits increase 5,827,204->6,910,825; reject broad flat-list approach.

Select only complete cells with >=10% sampled aggregate node reduction (seed 20261203): 105 cells, 139 sentinel rays, 992052 bytes. Reproducible bvg_select_sentinel_cache.py. Fresh seed 20261204: 10008 segments, 8373 blocked; 2200331->1400338 node visits (-36.36%), triangle tests identical 191462, 1845 individual samples slower, zero visibility mismatches and budget violations. This is sampled CPU evidence, not all FP32 rays or measured GPU speedup.

## Native selective sentinel variant
Optional --sentinel-cache on/reference uses identical shader binary with GI policy scalar 1/3; rejected and unmapped cells retain full traversal. Three native pairs all four output buffers bit-exact and exact to archived V24/V25 outputs. Ten input buffers exact. No quality gate rerun; capture-only.

| View | resolve ref ms | resolve on ms | summed pass median ref ms | on ms | archived ms | p99 ref/on ms |
|---|---:|---:|---:|---:|---:|---:|
| main1080 |6.582944|6.590592|10.815360|10.795168|10.914112|11.375152/12.290247|
| side720 |3.503872|3.572912|6.527008|6.601824|6.725408|6.834895/7.897018|
| close720 |4.442096|4.441312|7.822464|7.816848|7.792240|8.096866/8.131097|

Canonical frames 24..71, same pass accounting as BVG, not gameplay wall time. Single pairs, not randomized clock-controlled tests. Peak sentinel temperature 69.31C. No meaningful resolve improvement, two p99 regressions, no baseline promotion. No sentinel GPU counter instrumentation yet; telemetry measures V26 fine vs reference, not BFS1. No fresh 1080p side/close captures, no full quality gate, physical ground truth, dynamic geometry or non-Vulkan qualification.

## Tooling
New traversal-telemetry and sentinel-cache-oracle CLI, per-fragment log count heatmaps, BFS1 bake/select/oracle, runtime validation and two generated shader variants. 94 standalone tests, 35 selected CTests, Release build and shader sync passed. Existing MSBuild temp directory, CRLF and Python resource warnings remain. Initial shader generator argument variable shadowing fixed before build. No threshold relaxation, default changes, commit or push.

Evidence: artifacts/visual_guardian/v27_trace_*_audit/report.json, v27_sentinel_oracle.json (original combined performance flag), v27_sentinel_oracle_classified.json, v27_sentinel_selective_oracle.json, v27_sentinel_*_comparison.json, v27_summary.json. BFS1 fields under artifacts/project-horizon/analysis/gi_quality_v31_operations_repaired/fallback_sentinel{,_selective}.{field,json}. Checkpoints artifacts/bvg_v27_{traversal,sentinel}_checkpoint.

Next: profile shader execution divergence using actual GPU subgroup counters if supported, isolate register pressure and memory stalls, consider separating sparse expensive fallback into a compact compute queue rather than evaluating divergent BVH loops in the full-screen resolve. Retain prior renderer until controlled benchmark and output-equivalence evidence.
