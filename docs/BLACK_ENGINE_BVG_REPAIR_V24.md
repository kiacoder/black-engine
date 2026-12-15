# BVG renderer repair V24 - 2026-12-03

## Boundary attribution
Replayed all 55 newly flagged V23 LFX-003 witnesses at exact original thresholds; 22 at 720p and 33 at 1080p. All source-match blue.glb top triangles 1186/1187. Regional oriented receiver reference: mean maximum GI contrast error .621806 -> .006520 (22/22 improved) and .184922 -> .008121 (32/33 improved). Thus increased edge review counts do not establish physical defects. Initial concurrent Python witness process failed with Windows access violation; single-thread BLAS retry completed both resolutions.

## Adaptive density experiments and BTG2
Nested lattice decimation tested every divisor >=2 at the 8050 original sites and 448 separate probes per triangle, bounded relative error with .1 floor. All coarser candidates rejected; retained original sample count. Edge-concentrated symmetric barycentric warp normalizes b^gamma, with inverse power at lookup. Compared gamma 1,1.5,2 at 448 calibration and 576 separate numerical validation probes per triangle (both sets used to select final warp; not independent final qualification). Selected gamma 2 for coplanar pair 1158/1159 and 1.5 for 1186/1187. Each selected candidate improved all max/p95/mean error metrics on both sets. Same memory 579920 bytes, 8050 samples, compatible edge sampling within each pair; no claim exact shared-edge energy. New BTG2 magic and record mode validation; BTG1 unchanged. Optional --warped-triangle requires --triangle-gi. Release build and SPIR-V validation passed.

## Native results
| Metric |720p|1080p|
|---|---:|---:|
| Selected receivers |333|743|
| Changed HDR pixels vs V23 |244|545|
| Changed HDR pixels vs V22 |270|603|
| Changed outside selected coverage vs V22 |0|0|
| Changed old rectangles vs V22 |0|0|
| Max lookup error |4.72138e-5|1.65932e-5|
| Boundary receiver sample count |60|90|
| V23 mean sample error |.00257829|.00365046|
| V24 mean sample error |.00180621|.00164057|
| Original ridge witness error V23 |.003190|.010235|
| Original ridge witness error V24 |.011127|.006976|
| Median summed GPU ms |7.393376|10.914112|
| p99 summed GPU ms |7.745939|12.014118|
| Peak sampled GPU C |68.25|71.52|

Both native audits pass; same triangle selection, all six original V22 ridge centers still absent. Native LFX masks match archived CPU prediction for normal LFX counts. V23->V24 dark ridges 2602->2604 /5728->5731; sharp boundaries 7390->7383 /15021->15004; spikes unchanged 46 /152->153. 720p gate 61/68,1080p 59/68. One initial GPU preflight blocked at 64C/48% utilization, later native runs completed. Native full image and equipment crop inspected; subtle localized changes. Prior matched GI-zero used, no new BTG2 GI-zero capture. 1080p timing still fails; 720p original witness error worsened despite improved wider numerical accuracy. No baseline promotion. Regional probe model not path-traced physical truth, no held-out camera views or dynamic geometry qualification.

## Tooling
New adaptive density/warp experiment, BTG2 baker and shader variant, sharp-boundary witness and regional reference tools, archived preview script, three standalone tests and native ABI mode/version test. 85 default BVG tests and 26 selected CTests passed. Release and shader checks passed; existing MSBuild/CRLF warnings persist. No threshold relaxation, Git commit/push, full native suite or non-Vulkan qualification.

Evidence under artifacts/visual_guardian: v24_sharp_boundary_{witness,reference}_{720p,1080p}.json, v24_triangle_warp_experiment.json, v24_warped_cpu_preview_{720p,1080p}.json, v24_warped_triangle_{720p,1080p}, v24_warped_triangle_audit_{720p,1080p}.json, v24_native_warp_comparison.json, v24_native_review_1080p.png. Bake fields under artifacts/project-horizon/analysis/gi_quality_v31_operations_repaired/surface_triangle_{adaptive,warped}_runtime.{field,json}. Checkpoint artifacts/bvg_v24_warped_triangle_checkpoint.

Next: automatic source triangle coverage selection, independent held-out camera views, analyze the remaining boundary/lighting inconsistencies, and profile GI fallback and local shadows rather than continuing only localized cache refinements.
