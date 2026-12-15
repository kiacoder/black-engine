# BVG renderer repair V21 - 2026-12-03

## Expanded oriented surface cache
Expand V20 BOG1 from 16 to 60 patches across five eligible room assets. 26496 texels, 1911616 bytes, 256 finite-support samples, original sixteen chart geometry and six-lobe payloads exact (only offsets relocated). Four new assets: fabric 18 patches, graphite 14, blue 8, orange 4. Source triangles preserved through room AABB filtering. New --expanded-oriented / --bvg-expanded-oriented selects separate cache, requires oriented charts; original V20 file unchanged. Same shader, ABI limits, direct and fallback policy. Initial native launch failed before rendering due to argc >34, corrected cap to 48 with diagnostic; unknown/duplicate/incompatible flags still rejected. Release build passed.

## Native results
| Metric |720p|1080p|
|---|---:|---:|
| Sum GPU pass median ms |7.637264|10.992512|
| Sum GPU pass p99 ms |8.949376|11.745040|
| Native gates |61/68|59/68|
| New oriented receivers |238|534|
| Changed opaque HDR pixels |235|530|
| Changed outside new regions / prior regions |0 / 0|0 / 0|
| Max lookup error |1.90021e-5|1.98427e-5|
| Source-matched reference samples |78|96|
| Old mean demodulated GI error |.160601|.137453|
| New mean error |.00219732|.00411806|
| Peak sampled GPU C |68.88|72.64|

Both independent packed lookup and unchanged-region audits passed. Regional model error down 98.6% / 97.0% respectively. One 1080p sample excluded: (777,553), same graphite instance but adjacent flat triangle 979 instead of bevel 980/981; barycentric edge margin 7.52e-6 and depth match 25.7 micrometers. Raster/source edge ambiguity remains unresolved, not a confirmed false match. No independent physical path-traced accuracy claim. 1080p fresh GI-zero capture exactly matches all 15 checked V20 GI-zero buffers. 720p uses matched prior control.

1080p sharp boundary count 15023->15010, dark ridges 5744->5747; other normal LFX counts unchanged. 720p sharp boundaries 7386->7375, dark ridges 2606->2607; other counts unchanged. Archived CPU 1080p preview predicts GI-only 5414->5398, direct-only unchanged 27353; those attributed masks not rerun natively in this iteration. 720p median/p99 slower than V20; 1080p median slightly slower, p99 lower. Timing gate at 1080p still fails. No promotion; V12 remains preferred overall. General curved geometry, holdout views, non-Vulkan, physical visibility validation and full native suite not qualified.

## Tooling
New bvg_expand_oriented_charts.py and bvg_expanded_oriented_audit.py, CLI and two regression tests. 76 default BVG tests and 19 selected CTests passed. Release build, existing shader sync and git diff --check pass; existing MSBuild/CRLF warnings persist. No threshold relaxation or Git commit/push.

Evidence: artifacts/visual_guardian/v21_expanded_verified_{720p,1080p}, v21_expanded_native_audit_{720p,1080p}.json, v21_expanded_cpu_preview_1080p.json, v21_expanded_cpu_model_audit_1080p.json, v21_source_edge_audit.json, v21_expanded_zero_1080p, v21_gi_zero_identity.json. The initial incomplete capture is v21_expanded_oriented_1080p. Bake under artifacts/project-horizon/analysis/gi_quality_v31_operations_repaired/surface_oriented_expanded_runtime.{field,json}. Checkpoint artifacts/bvg_v21_expanded_oriented_checkpoint.

Next: improve spatial broad-phase lookup and prove equivalent patch selection; investigate introduced dark ridge candidates and remaining GI discontinuities; develop source-triangle coverage for nonrectangular surfaces. Benchmark before promotion.
