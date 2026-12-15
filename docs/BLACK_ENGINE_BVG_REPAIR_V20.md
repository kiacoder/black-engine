# BVG renderer repair V20 - 2026-12-03

## Oriented surface cache
New bounded BOG1 append-only cache preserves the BSG3 field and all old irradiance paths. Source mesh rectangle extraction pairs indexed adjacent coplanar triangles and verifies right angles, fourth corner, dimensions and narrow sloping surface eligibility. The experimental bake selects the teal asset, not screen coordinates. 16 patches, 5368 texels, 256 finite-support samples, six RGB irradiance lobes per texel, 387584 bytes. Base and chart fingerprints bind the appendix to validated fields. The manifest is bound by the existing BSG3 fingerprint; asset SHA256 is recorded in the bake report, not enforced against live asset bytes by native validator.

Optional --oriented-charts / --bvg-oriented-charts requires refined charts and compact primitive plane, excludes local metric. Separate Vulkan resolve variant uses binding 14 and FrameGraph dependency, compact raster slopes for geometric normal matching, 0.15mm plane tolerance, 0.1mm tangential tolerance, dot >=.9995 for primitive normal and >=.90 for shading normal. Global patch AABB early rejection, max 64 records, max 32768 texels. Bilinear six-lobe interpolation with shading-normal squared weights. Direct BRDF, existing chart and fallback paths, reflected shading unchanged. Static cache only; no dynamic update or general curved mesh coverage.

## Native results
| Metric |720p|1080p|
|---|---:|---:|
| Sum GPU pass median ms |7.417824|10.945888|
| Sum GPU pass p99 ms |8.058702|12.418320|
| Native gates |61/68|59/68|
| Oriented receivers |69|127|
| Changed opaque HDR pixels outside oriented region |0|0|
| Max absolute independent lookup error |5.921715e-6|6.299686e-6|
| Peak sampled GPU C |66.79|69.34|

Eleven matched input buffers identical to V18 both resolutions. Native independent patch audit passed; 1080p all 15 target transitions agree in contrast sign with oriented regional integration, mean absolute contrast error .746305 -> .026231 (-96.5%). This is a match to the regional probe transport model, not independent path-traced physical truth. No unselected opaque HDR changes. New 1080p oriented GI-zero native replay matches 15 checked buffers byte-for-byte to V18 GI-zero, including opaque HDR, glass HDR and display. 720p matched control captured with old chart policy. Native full-frame and enlarged cart crop inspected; improvement is localized and visually subtle at full image.

1080p V18->V20 contact candidates 2280->2265, sharp boundaries 15025->15023, all other LFX review counts unchanged. 720p contacts 1389->1379, sharp boundaries 7387->7386, other counts unchanged. Contact masks remain above V16 at 720p (1374). Native quality gates still fail, 1080p timing gates remain unmet. No baseline promotion. V12 preferred overall; V20 preferred over V18 for this localized transport experiment, subject to future holdout qualification.

## Geometry eligibility inventory
Scene room scan found 60 candidate rectangular sloping patches / 26496 texels across 5 opaque instances, including teal's 16 patches. Other eligible assets: fabric (18), graphite (14), blue (8), orange (4). This is eligibility only, not a confirmed transport defect. Scope of this bake deliberately remains teal; other assets require measured validation.

## Tooling
New bvg_pack_oriented_charts.py, bvg_oriented_chart_audit.py, shader generator, ABI validator and regression tests. Release build and SPIR-V validation, 74 default BVG tests plus one optional oriented integration test, 18 selected CTests, 17 malformed oriented-table rejection cases, previous 19 malformed BSG chart cases, git diff --check pass. Existing MSBuild temporary-directory/CRLF warnings persist. No threshold relaxation, commit/push, full native suite, non-Vulkan or holdout-view qualification.

Evidence under artifacts/visual_guardian: v20_oriented_charts_{720p,1080p}, v20_matched_zero_720p, v20_oriented_zero_1080p, v20_gi_zero_identity.json, v20_oriented_chart_audit_{720p,1080p}.json, v20_native_review_1080p.png, v20_oriented_geometry_inventory.json. Bake field and JSON under artifacts/project-horizon/analysis/gi_quality_v31_operations_repaired/surface_oriented_runtime.{field,json}. Checkpoint artifacts/bvg_v20_oriented_chart_checkpoint.

Next: validate other eligible rectangular patches against oriented reference and native holdout views, improve runtime broad-phase selection, investigate remaining GI-only discontinuities and source geometry visibility consistency, then reduce 1080p GPU time. General curved surfaces still unsupported by rectangle cache.
