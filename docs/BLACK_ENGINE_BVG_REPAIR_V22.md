# BVG renderer repair V22 - 2026-12-03

## Conservative spatial acceleration
Runtime-generated OGI1 quarter-meter spatial mask appended after the validated 60-patch BOG1 cache. 21x13x35 cells, 76472 bytes, two 32-bit masks per cell. Conservative padded patch bounds and original sorted patch evaluation preserve tie ordering and shading. Bounded regional domain, fail closed for unsupported grid dimensions. Optional --oriented-grid and --oriented-grid-early select separate shader variants; old linear variant retained. Early variant queries mask before primitive reconstruction, avoiding unnecessary raster-plane reads and normal computation.

| Metric |720p|1080p|
|---|---:|---:|
| Linear patch candidate checks (CPU replay) |3874200|8711820|
| Grid candidate checks (CPU replay) |17785|39939|
| Empty mask broad-phase pixels |53906|121224|
| Selected receivers |307|661|
| Lost selected receivers |0|0|
| V21 median summed GPU ms |7.637264|10.992512|
| V22 grid median ms |7.424576|11.068336|
| V22 early grid median ms |7.404528|10.723344|
| V21 p99 ms |8.949376|11.745040|
| V22 early grid p99 ms |7.758769|11.172602|
| Early grid resolve median ms |4.213232|6.567344|
| Early grid peak sampled GPU C |73.32|73.95|

All four native comparisons pass, 15 captured buffers bit-identical to V21 each (including final display, opaque HDR, glass HDR and sun/local shadow inputs). Candidate count drops by 99.54%, not equivalent to GPU speedup. Single-run early variant improves summed median by 3.05% / 2.45%, not a controlled repeated benchmark. Initial grid variant peak 75.45C at 720p, 72.29C at 1080p. Strict preflight deferred one 720p launch at 67.50C, later passed. All LFX counts unchanged; 720p 61/68 and 1080p 59/68 quality gates. 1080p performance budget still unmet. Early variant preferred for further V21 experiments, no overall baseline promotion.

## Dark ridge witness attribution
V21 introduced 2/4 new dark-ridge pixels, removed 1/1 at 720p/1080p, net +1/+3. Every new center is unchanged in HDR. Reconstructed exact witness triplets and opaque source geometry: all on blue.glb, brighter neighbor on triangle 1172 with oriented GI. At 720p two unchanged centers on triangles 1158/1159 use fallback, demodulated GI ~1.40-1.42 versus oriented regional reference ~1.96-2.02. At 1080p four centers on triangle 1186 use axis chart 47, measured ~1.42-1.71 versus oriented regional reference ~.82-.94. Opposite errors imply transport inconsistencies, not a universal darkening defect. New bevel neighbors agree closely with regional reference. No new shading repair applied to those centers; need consistent general triangle/axis chart transport and held-out camera tests. Regional model is not independent physical truth.

## Tooling
New conservative runtime grid builder, two shader generators, bvg_oriented_grid_audit.py, bvg_dark_ridge_witness.py, three standalone tests and native grid boundary test. 79 default BVG tests and 22 selected CTests pass; Release builds and shader synchronization passed. Existing MSBuild temporary-directory/CRLF warnings persist. No threshold relaxation, Git commit/push, full native suite or non-Vulkan qualification.

Evidence under artifacts/visual_guardian: v22_oriented_grid_{720p,1080p}, v22_early_grid_{720p,1080p}, corresponding v22_*_grid_audit JSON, v22_dark_ridge_localization.json, v22_dark_ridge_witness_{720p,1080p}.json, v22_dark_ridge_reference_{720p,1080p}.json. Checkpoints artifacts/bvg_v22_oriented_grid_checkpoint and artifacts/bvg_v22_early_grid_checkpoint. Next: generalized triangle GI on the blue geometry, validate axis chart 47 transport, and profile expensive resolve fallback and local shadows separately.
