# BVG V56 — residual lighting and performance gates — 2026-12-06

## Current gate inventory

The current V54 chart-50 diagnostic candidate remains **59/68** on Visual Guardian: 7 lighting-review checks and 2 performance checks fail. This is not a production candidate and remains rejected; V46 stays the accepted baseline.

| Check | Finding | Affected pixels |
|---|---|---:|
| BVG-LFX-001 | Bright ridge / wedge / leak candidate | 3,393 |
| BVG-LFX-002 | Dark ridge / occlusion stripe candidate | 5,715 |
| BVG-LFX-003 | Unexplained sharp lighting boundary | 15,031 |
| BVG-LFX-004 | Localized chromatic lighting discontinuity | 52 |
| BVG-LFX-006 | Bright contact inversion candidate | 2,250 |
| BVG-LFX-007 | Isolated lighting spike / pinhole | 138 |
| BVG-LFX-008 | High-contrast underlit patch | 15 |

Performance failures:

- Summed median GPU pass duration: 11.123952 ms against 8.333333 ms.
- Summed GPU-pass p99: 11.66612192 ms against 10.41666667 ms.

The current build is executable SHA-256 `284269290584579357805c2a36b3fe4c7e10de09a732bf4fb965d1e43638b767`. A matched same-build pair (same scene, same flags except `--bvg-chart50-refined`, 48 BVG steady-state frames) measured:

- No-chart50 baseline: 11.384656 ms sum of median passes; 12.818492 ms summed-pass p99.
- Chart-50 repeat: 11.367168 ms sum of median passes; 13.067457 ms summed-pass p99.

The median difference is only -0.017488 ms and p99 differs by +0.248965 ms; this does not show a meaningful chart-50 performance cost. Both configurations fail the absolute 8.333333/10.416667 ms limits. The earlier current-candidate capture measured 11.123952/11.666122 ms, showing some run-to-run variance.

A second same-build experiment using the V46 live-queue-vector configuration (`--bvg-live-queue-vector --bvg-diagnostic-forward-final --bvg-fallback-fine-on`) measured 7.829728 ms sum of median passes and 7.988779 ms p99, passing both performance limits. This points to the GI resolve path/configuration, not chart-50 itself: the current full-screen resolve median is about 6.92 ms, while the queue-vector resolve is about 1.13 ms plus a 2.30 ms queue pass. The queue-vector capture does not yet include chart-50; compatibility and image/quality equivalence must be tested before using it as a candidate. The historical V46 binary (`d76d8501...`) remains a different executable and is not the basis for this same-build result.

## Mask attribution and V55 path join

| Mask | Pixels | Direct-dominated | GI-dominated | Mixed | V55 volume witnesses* |
|---|---:|---:|---:|---:|---:|
| LFX-001 | 3,393 | 1,858 | 457 | 1,078 | 0 |
| LFX-002 | 5,715 | 2,793 | 2,440 | 482 | 24 |
| LFX-003 | 15,031 | 9,507 | 3,869 | 1,655 | 29 |
| LFX-004 | 52 | — | — | — | 0 |
| LFX-006 | 2,250 | 1,384 | 541 | 325 | 0 |
| LFX-007 | 138 | 46 | 87 | 5 | 31 |
| LFX-008 | 15 | 0 | 15 | 0 | 0 |

*Volume witness counts are mask memberships, not unique pixels. The three overlapping masks account for 84 memberships across 74 unique V55 volume receivers. Their per-mask maximum scaled errors are 1.184e-6 (LFX-002), 2.723e-6 (LFX-003), and 9.156e-7 (LFX-007). Every exactly-zero actual GI witness in these groups is also zero in the replay. This validates only the volume-GI component at these sampled positions; it does not clear any complete LFX mask or validate its direct-light contribution.

LFX-001 and LFX-006 have no volume-path witnesses in this contact set and are primarily direct-dominated. LFX-004 has no scalar direct/GI classification because its failure is chromatic; its dedicated matched-control audit is below. LFX-008's 15 underlit pixels were separately classified: all 15 select chart index 1, with no oriented, triangle, or volume dispatch. Exact chart replay matches the native GI contribution (maximum scaled RGB error 1.573421e-6). The native normalized GI median is 0.0347623 (range 0.0302662–0.0392813); direct-only proxy is zero. A separate 128/256-sample regional probe reintegration gives median 0.0347638 and maximum absolute normalized-luma difference 0.000160917. This strongly supports that the low value is present in the chart data and is consistent with the regional probe model; it does not prove ground-truth illumination or clear the underlit mask.

Evidence: `artifacts/visual_guardian/v56_attribution_summary.json`, `artifacts/visual_guardian/v56_lfx_volume_path_join.json`, and `artifacts/visual_guardian/v56_lfx008_underlit_audit.json`.

## Existing physical evidence

### LFX-004 matched-control chroma audit

All **52/52** diagnostic pixels reproduce the detector's local pair eligibility and chroma threshold from the current HDR capture. The same neighbor pairs were evaluated in the matched GI-zero direct-light control and in the nonnegative GI residual:

- Direct-only control reproduces the chroma threshold at 6/52 pixels.
- GI residual alone reproduces it at 0/52 pixels.
- Neither isolated component reaches the threshold at 46/52 pixels.
- Full-HDR chroma score: median 0.506661, p95 0.591602. Direct-only median 0.066876; GI-residual median 0.023350.
- Mean chroma-vector cosine with the full-HDR direction is +0.429 for direct-only and -0.801 for GI residual.

The strongest witnesses show the direct-only color direction aligned with the full-HDR discontinuity while the GI residual generally opposes it. This is evidence against an isolated GI-only chroma defect; the detector responds to the combined spectrum. Chroma is nonlinear in radiance, so this does not establish a unique physical cause. LFX-004 remains failed pending a physical color/reference check; no mask was cleared.

Evidence: `artifacts/visual_guardian/v56_lfx004_chroma_audit.json` and `artifacts/visual_guardian/v56_lfx004_chroma_summary.json`.

### Opaque point-shadow geometry

The new current-report spatial sample covers 12 receiver pixels in each of LFX-001/002/003/006/007: **60 pixels, 409 unique texels, 408 geometry matches, 1 potential unexpected-depth sample, 0 missing-caster and 0 edge-ambiguous samples**. The sole mismatch is LFX-002 pixel [1857,657], light 7 / face 3 / sample 0 / texel [59,26]: atlas depth 2.758020 versus center-ray wood-mesh depth 2.863001 (`wood.glb`, triangle 95, barycentric margin 0.041526).

This is the same atlas texel as the V37 subpixel audit. V37 found that the center ray and most subpixel offsets hit the wood triangle, while a +X subpixel offset intersects orange geometry (`orange.glb`, triangle 518) at the atlas depth. That makes this a known raster-coverage ambiguity, not evidence of a broad missing caster. It remains unresolved until the exact raster coverage rule is independently established. The earlier 120-pixel/891-texel audit also found one separate edge-ambiguous LFX-003 sample at [317,599]; the new 12-per-mask sample did not hit that exact texel, so it remains open. LFX-007's dedicated sample still matches 102/102 texels. These are sampled opaque-caster checks; alpha-tested/cutout casters and full-map coverage are not certified.

Evidence: `artifacts/visual_guardian/v56_lfx_shadow_geometry_12_current.json`, `artifacts/visual_guardian/v56_lfx_shadow_geometry_12_current_summary.json`, and `artifacts/visual_guardian/v37_subpixel_audit.json`.

V55 independently validates all 74 volume/probe witnesses in the matched GI-on/GI-zero contact set (max scaled error 2.723056e-6). This validates the baked volume transport/visibility replay at those positions; it does not prove that the entire scene's lighting is physically correct.

## V56 status

1. **Point-shadow geometry sample complete:** 60 current-report receiver samples across five masks, 409 unique texels, 408 matches, one known LFX-002 subpixel-coverage ambiguity, zero missing-caster findings. The separate earlier LFX-003 edge-ambiguous texel remains open.
2. **LFX-004 chroma control complete:** all 52 detector pixels reproduced; direct-only threshold 6/52, GI-residual threshold 0/52, neither isolated component 46/52. This points to a combined-spectrum detector response, not an isolated GI-only fault. The mask remains failed.
3. **LFX-008 underlit audit complete:** 15/15 chart-path witnesses reproduce exactly; a separate regional probe model agrees closely. The low illumination is encoded in chart 1, but there is no independent path-traced ground truth; the mask remains failed.
4. **Same-build performance comparison complete:** no-chart50 baseline and chart50 repeat differ by -0.017488 ms in summed median passes and +0.248965 ms in p99; both fail the absolute gates, so chart-50 is not the cause. The same current executable with V46 live-queue-vector flags passes both timing gates (7.829728/7.988779 ms), but that capture is ungated and does not include chart-50. Next: test whether chart-50 is actually supported by the queue-vector resolve path, then verify image equivalence and run Visual Guardian before considering any candidate.
5. No production shader/default changes. No thresholds relaxed, no mask suppressed, no candidate promoted. Since only audit scripts and evidence docs changed, no Release rebuild or CTest run is warranted yet; targeted Python audit tests will be run before closing V56.

## Evidence

- Current gate report: `artifacts/visual_guardian/v54_chart50_current_candidate_quality/report.json`
- Failure extraction and mask-to-GI attribution: `artifacts/visual_guardian/v56_failure_summary.json`, `v54_chart50_current_attribution.json`, `v56_attribution_summary.json`, `v56_lfx_volume_path_join.json`
- V55 volume replay: `artifacts/visual_guardian/v55_volume_probe_audit_verified.json`
- LFX-004 chroma audit and summary: `artifacts/visual_guardian/v56_lfx004_chroma_audit.json`, `v56_lfx004_chroma_summary.json`
- LFX-008 chart/underlit audit: `artifacts/visual_guardian/v56_lfx008_underlit_audit.json`
- Current spatial shadow sample: `artifacts/visual_guardian/v56_lfx_shadow_geometry_12_current.json`, `v56_lfx_shadow_geometry_12_current_summary.json`; prior reference `v37_subpixel_audit.json`
- Historical shadow samples: `v54_lfx_shadow_geometry_64.json`, `v54_chart50_lfx_shadow_geometry_24_per_mask.json`
- Same-build timing comparison: `artifacts/visual_guardian/v56_perf_existing_capture_comparison.json`; captures `v56_perf_base_current`, `v56_perf_candidate_current_r1`, and `v56_perf_v46config_current`.
- Audit sources: `tools/bvg_shadow_geometry.py`, `tools/bvg_lfx004_chroma_audit.py`, `tools/bvg_lfx008_underlit_audit.py`

No production shader/default changes, threshold relaxation, commit or push.
