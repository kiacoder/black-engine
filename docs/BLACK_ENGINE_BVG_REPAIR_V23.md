# BVG renderer repair V23 - 2026-12-03

## Triangle GI lattice
Introduced optional BTG1 bounded barycentric irradiance cache, appended after existing BSG3/BOG1/OGI1 tables. Source triangle basis chooses a well-conditioned corner while preserving winding. Arbitrary nondegenerate triangular domains, six RGB irradiance lobes per vertex, triangular lattice with piecewise affine interpolation, no extrapolation outside the receiver triangle beyond 20 micrometer edge tolerance. Native validator checks geometry, winding, finite nonnegative energy, bounded subdivisions/records/payload, and exact oriented/axis chart fingerprints. Existing rectangle precedence and direct/fallback formulas retained. Shader requires --triangle-gi and --oriented-grid-early. Scope is static source geometry; no dynamic update or general curved-surface continuity guarantee.

First bake: blue.glb instance 151, complete triangles 1158,1159,1186,1187; 54/54/69/69 subdivisions, 8050 samples, 579920 bytes, 256 integration samples per site. Source IDs selected from V22 witness evidence and adjacent coplanar faces. Not a whole-scene automatic coverage solution.

## Native results
| Metric |720p|1080p|
|---|---:|---:|
| Triangle receivers |333|743|
| Changed opaque HDR pixels |271|603|
| Changed outside triangle coverage |0|0|
| Changed existing oriented rectangles |0|0|
| Max lookup error |1.178631e-5|1.057412e-5|
| Reference witness samples |4|8|
| Old mean demodulated GI error |.298699|.824022|
| New mean error |.003190|.010235|
| Median summed GPU ms |7.661760|10.797072|
| p99 summed GPU ms |10.834585|11.469109|
| Peak sampled GPU C |70.91|69.45|

Both native lookup/isolation audits passed, reference errors down 98.93%/98.76% on selected witnesses. All six V22 dark-ridge centers disappear from review masks. GI-zero replay 15 checked buffers byte-identical to V21. Regional model is not independent physical truth; these are targeted samples, no held-out views. No full frame source-triangle ownership verification. 720p dark ridge 2607->2602 (11 introduced,16 removed), sharp boundary 7375->7390 (22 introduced,7 removed). 1080p dark ridge 5747->5728 (19 introduced,38 removed), sharp boundary 15010->15021 (33 introduced,22 removed), spike 154->152. Other normal LFX counts unchanged. Native quality gates 60/68,59/68; 720p tail regressed and 1080p performance budget unmet. No baseline promotion. V22 remains preferred for experimental performance comparisons and V12 remains overall preferred.

## Tooling
New bvg_pack_triangle_gi.py, bvg_triangle_gi_audit.py, shader generator, ABI validator and three standalone tests (lattice indices, affine exactness including edges, skew and degenerate basis). Native ABI test rejected 16 malformed tables. 82 default BVG tests and 24 selected CTests passed; release build and shader sync passed. Git diff --check passed with existing CRLF warnings. No threshold relaxation, Git commit/push, full native suite, screenshot visual review or non-Vulkan qualification.

Evidence under artifacts/visual_guardian: v23_triangle_gi_{720p,1080p}, v23_triangle_audit_{720p,1080p}.json, v23_triangle_zero_1080p, v23_gi_zero_identity.json. Bake field and report under artifacts/project-horizon/analysis/gi_quality_v31_operations_repaired/surface_triangle_runtime.{field,json}. Checkpoint artifacts/bvg_v23_triangle_gi_checkpoint.

Next: classify introduced boundary witnesses, improve adaptive anisotropic triangle lattice density and spatial indexing, validate held-out views, profile GI fallback and local shadow stages. Do not repair by blindly smoothing lighting.
