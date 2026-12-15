# BVG renderer repair V25 - 2026-12-03

## Held-out camera validation
New camera-only presets side and close preserve original manifest and baked field fingerprints. Runner requires --capture-only for alternate views; authored-camera ROI gates not reused. Independent pose validation at final frame 79, matched GI-zero controls and eleven checked input buffers. Both 720p views rendered with V24 warped triangle GI.

| Metric |side|close|
|---|---:|---:|
| Axis chart receivers |772858|813228|
| Oriented rectangle receivers |264|386|
| Triangle receivers |522|388|
| Maximum scaled packed lookup error |8.03463e-5|9.98670e-5|
| Lookup errors above .003 |0|0|
| Negative nonleaf GI pixels |0|0|
| Regional diffuse fallback receivers |41598|49168|
| Area-light sample upper bound |4956196|5679364|
| Direct BRDF unambiguous pixels |920452|920313|
| Direct BRDF excluded pixels |1148|1287|
| Direct BRDF mismatches |0|0|
| GI-only review candidates |2555|3307|
| Direct-only review candidates |13284|12101|

Total 1587646 chart receiver lookups, 1840765 unambiguous direct pixels. Direct oracle uses captured shadow maps; not independent caster geometry. Native full-frame images and review overlays inspected. Remaining walls/ceiling, furniture contacts and equipment review candidates are visible; no blanket quality pass. No 1080p holdout yet.

## Fallback profiling
Diagnostic-only compile-out variant and same-binary uniform toggle. Full GI and GI-zero captures preserve normal production shading. Canonical timings use frames 24 through 71, not whole-frame elapsed time. Existing initial audit timing values use frames 8 through 79; canonical report supersedes these for comparisons.

| Resolve median ms |side|close|
|---|---:|---:|
| Original full GI |3.514400|4.408464|
| GI-zero |.369312|.388816|
| Compile-out fallback |.449712|.465776|
| Same-binary fallback on |not run|4.474880|
| Same-binary fallback off |not run|.464784|

Compile-out side passes outside error tolerance 1e-4; close fails with two unexpected brightening pixels (843,371 cabinet_dark.glb triangle48; 1270,630 fabric.glb triangle3645), max .014967. Retain failure, do not infer direct-light cause without proof. Same-shader close experiment resolves isolation: identical executable/manifest hash, camera difference only GI policy scalar 1->2, unchanged eleven input buffers except that scalar; on HDR bit-identical to original close capture. Fallback removal changes 47210 HDR pixels, 47130 above 1e-4; zero exact outside changes, zero unexpected brightening above tolerance. Measured resolve difference 4.010096ms, diagnostic only (clock and workload effects remain). No production fallback disabled or visual policy promoted. Peak sampled GPU 70.66C. Full total frame budget not measured by this profiler; geometry/resolve/forward sum excludes other passes.

## Automatic source selection
New deterministic spatial GI review ranking; 20 side +21 close source-matched opaque diffuse samples, no skipped sampled receivers. Source geometry and regional receiver integration, not physical ground truth. Largest sampled errors: side soil.glb tri79 .450423, teal.glb tri1028 .436638; close teal.glb tri2423 .394009, soil.glb tri76 .229922, orange.glb tri49 .213822, floor.glb tri61372 .171386. Prioritize these surfaces for transport investigation; no automatic bake or correction yet.

## Tooling
New holdout-view, holdout-surface-rank commands and native-oracle --view; two diagnostic shader variants; three standalone tests. 88 default BVG tests, 29 selected CTests, Release builds, shader sync and git diff --check pass. Existing MSBuild temporary-directory and CRLF warnings. No full native suite, non-Vulkan, physical visibility or dynamic geometry qualification. No threshold weakening, commit/push or baseline promotion.

Evidence under artifacts/visual_guardian: v25_holdout_{side,close}_{on,zero,audit}_720p, v25_holdout_{side,close}_direct_oracle.json, v25_profile_no_fallback_{side,close}_720p, v25_fallback_ablation_{side,close}_720p, v25_profile_close_outliers.json, v25_toggle_close_{on,off,audit}_720p, v25_profile_canonical_timings.json, v25_ranked_surfaces_{side,close}_720p.json, v25_holdout_review.png. Checkpoints artifacts/bvg_v25_{holdout,profile,profile_toggle}_checkpoint.

Next: profile cached-segment traversal and conservative visibility certificates, reduce fallback traversal without removing GI, compare bit-exact outputs across three cameras and 1080p. Use ranked surfaces for targeted repair only after reference evidence.
