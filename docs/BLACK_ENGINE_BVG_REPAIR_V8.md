# BVG renderer repair V8 — 2026-12-02

Status: promising opt-in candidate; not fully qualified, not a new default or accepted baseline.

## Diagnosis and experiments
The archived cart wheel and ventilation support wedges were traced to localized lighting discontinuities, including binary GI probe visibility. A native eight-ray finite support packet (.18m) reduced some wedges but increased dark patches (36 to 1043), failed repeatability and cost 132.093ms median at 720p. Rejected. Expanded conservative swept-endpoint candidate cache: 20,000 sampled segments, 5,047 intersected leaves, no omissions; not exhaustive.
Independent two-bounce regional CPU surface bake (23,140 texels, 64 hemisphere paths) ran in 21.781s but produced excessively dark walls and seams. Rejected. It remains experimental.

## Combined candidate
- Offline finite-support visibility integration using 64 low-discrepancy endpoints per probe, support +/- .35m clamped to probe domain. Six world-space room-plane charts, 32,560 texels, .1m spacing; bake 18.406s; packed field 521,780 bytes. Runtime bilinear lookup with base GI fallback on uncharted geometry. Retains previous baked probe radiance (not rebaked to new area lights). Not a dynamic GI solution or proof of physically exact energy transport.
- Surface loader validates bounded chart layout, source base field and manifest fingerprints, sun and light record metadata. Individual asset contents are not independently fingerprinted; rebake on scene edits.
- 16 rectangular emissive fixtures verified against lens geometry. Four Gauss-Legendre samples per lens, half extents .53375m and .11375m, vertical offset .258m from original point. 384 independently rastered cube-face subtiles, 130x130 guarded, same 3120x2080 atlas allocation. Original center range envelope, sampled cosine/inverse-square transport, conservative expanded shadow range. No arbitrary ambient or image blur. Approximate quadrature, not a fully general area-light renderer. Reflected and main shader paths share policy. Native and CLI reject mixing area-light policy with incompatible two-bounce surface bake.
- Independent FP64 direct oracle on matched GI-zero 1080p: 2,071,035 unambiguous comparisons, zero mismatches; max scaled error .00061082. Tests evaluation against captured atlas, not exhaustive independent raster validation.

## Native results
| Metric | V7 720p | V8 720p | V7 1080p | V8 1080p |
|---|---:|---:|---:|---:|
| GPU summed-pass median ms |8.13208|7.683584|11.633056|11.033312|
| GPU summed-pass p99 ms |8.537521|8.127315|12.232763|11.664923|
| Wheel bright ridge ROI |358|0|749|0|
| Wheel sharp boundary ROI |520|0|1044|0|
| Vent bright ridge ROI |729|146|1610|315|
| Vent sharp boundary ROI |1867|160|3888|326|
| Orange case boundary ROI |125|46|281|100|
| Global LFX-001 |3701|1715|8795|4165|
| Global LFX-002 |4524|3007|10234|6810|
| Global LFX-003 |18313|9824|39145|20522|
| Global LFX-004 |188|188|627|627|
| Global LFX-005 |13|0|14|0|
| Global LFX-006 |1760|1621|3093|2797|
| Global LFX-007 |165|76|559|320|
| Global LFX-008 |36|7|32|15|

Candidate captures: 59/66 at 720p and 60/69 at 1080p. Matched 1080p GI-zero attribution: 61/72; LFX-009 non-leaf nonnegative contribution passes; LFX-010 24931 to 11901, LFX-011 33518 to 29026. Seven lighting review failures remain, plus two 1080p timing failures and two attribution review failures when control supplied. Review masks may overlap and include valid shading; not physical bug counts. New policy intentionally differs from archived reference, so old reference-equality checks not enabled. Strict temporal, motion and cross-resolution checks pass. No acceptance threshold changed. Both native images inspected: wheel wedge gone; remaining ceiling/duct/furniture shading requires review. 1080p 384-face atlas raster 288.578ms (static preparation, not included in frame median); peak measured GPU 74.07C. Summed GPU pass measurements are not end-to-end FPS.

Release capture target builds; 20/20 targeted CTests pass. Existing MSBuild temporary-directory warnings remain. No commit/push/promotion. Source checkpoint artifacts/bvg_v8_soft_transport_checkpoint.

## Reproduce
Candidate runner flags: --surface-gi --filtered-probes --area-lights --frustum --fused-mrt --lean-readback --stage-host --temporal --motion. Requires validated surface_filtered_runtime.field alongside the existing regional GI field. Native artifacts: artifacts/visual_guardian/v8_filtered_area_720p, v8_filtered_area_1080p, v8_area_zero_1080p, v8_filtered_area_attributed_1080p; v8_area_oracle_1080p.json. See tools/bvg_bake_filtered_probes.py and its --help. Reject experiments remain optional; no change to default capture policy.

Next: validate and classify remaining contact/stripe/chromatic/specular regions with independent transport controls, improve uncharted object transport and rebake probe radiance for rectangular emitters; meet 1080p timing budget. Do not equate smooth lighting with exact physical transport.
