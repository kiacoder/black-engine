# BVG repair V1 — 2026-12-02

## Scope and accepted changes
Station 04 experimental native Vulkan capture. Existing BVG acceptance thresholds retained. Production renderer is not promoted. Default BVG capture now selects repaired lighting and the optimized planar prepass; --legacy and --full-planar retain controls.
- Ceiling fixture photometry: one-sided downward angular factor, bounded near-field denominator d²+0.55², based on approximately 1.08m x 0.24m fixture. Same model for main and reflected GI shader direct terms and independent CPU oracle. Approximation, not measured photometry; existing baked GI field unchanged.
- Reflection background: CPU atmospheric sky transfer evaluated on 32x16 world-space patch, with 20% FOV margin; native RGB-only write preserves zero depth/alpha. No complete sky/sun disk implementation. Glass shader and independent optics oracle now account for that background.
- Exposure 0.18 -> 0.12 for the fixture; no automatic exposure claim.
- Exact GI traversal optimization and reflected depth prepass with read-only EQUAL test, early fragment tests and conservative AABB culling. New opt-in depthEqualV1 state validated for read-only color passes; Vulkan and D3D12 mapping, reduced backends reject. Native validation Vulkan only.
- Asset audit differentiates constant per-triangle UV sampling from nonconstant collinear UVs. No speculative asset geometry changes.

## Native results
| Run | Checks | Median summed GPU passes ms | p99 ms |
|---|---:|---:|---:|
| repair_v1_720p | 54/56 | 15.820720 | 17.469499 |
| repair_v2_720p | 54/56 | 10.968016 | 11.970863 |
| repair_v2_1080p | 56/59 | 16.306064 | 45.751285 |

All four previously failing visual targets now pass at both resolutions. 720p ceiling ratio 12.55188 -> 3.598986; wall ratio 7.65708 -> 2.671635; black reflection background fraction 1 -> 0; clipping fraction 0.006573 -> 0. 1080p ceiling 3.615316, wall 2.692819, black reflection and clipping 0. Cross-resolution display MAE 0.749947/255, smooth bad fraction 0.000240343. All optical, temporal and motion checks passed. 1080p GPU peak 80.47C. 720p median improves 30.67% from repair v1, planar pass 6.787808 -> 2.276336 ms. Opaque HDR and G-buffer byte identical. Planar depth 1354 differences (45 >1e-5 relative); 138 planar HDR pixels and 78 glass HDR pixels exceed 0.003 scaled difference. No gained/lost coverage. Final display differs at most one 8-bit code, zero pixels >8. Depth ties remain sensitive; no exact reflection equivalence claim.

Native direct-light oracle (repair_native_oracle.json): 921600 tested, 921297 unambiguous, 303 excluded, zero mismatches above original 0.003 tolerance; max 0.000606165. New light model qualifies; old discrepancy's root cause not independently proven. GI control 911514 non-leaf samples, 904820 positive contributions, zero negative beyond tolerance. Emission 921600 samples, zero additive mismatches.

## Rejected experiments
Half-resolution GI with conservative reconstruction: 12.639808 ms median, 13.480146 ms p99, display fraction >8 delta 0.00244466, exceeds 0.001 limit. Triangle-level conservative GI candidate cache: 10000 sampled rays, 3045 blocked, zero disagreements; byte-identical native outputs vs v2 but measured 12.344848 ms median, 17.652057 ms p99. Neither promoted. Restored full-resolution v2 source and regenerated shader assets. Rejected experiment source and generated assets preserved under artifacts/bvg_rejected_gi_experiments.

## Asset findings
104 unique assets / 151 instances; zero degenerate geometric triangles; all 474944 zero-area UV triangles constant per triangle, zero nonconstant collinear cases. Constant UV can be intended palette sampling (confirmed in cable generator); material intent not proven for every asset. 980 AABB overlap candidates remain broad-phase only. Exact narrow-phase and semantic checks still required. Coplanar draw-order tie in native lab not confirmed renderer defect.

## Remaining failures
720p median and p99 budgets remain above 8.333ms and 10.4167ms respectively. 1080p also fails pacing ratio (2.806089). GPU pass sum is not full end-to-end frame time. No 120 FPS claim. Next: reduce static GI traversal cost without sacrificing quality, eliminate timing spikes, then qualify actual scene/material geometry intersections. Visual inspection still shows dark ceiling, uneven illumination and coarse distant foliage; passing fixture metrics does not establish photorealism.

Evidence: artifacts/visual_guardian/{repair_v1_720p,repair_v2_720p,repair_v3_720p,repair_v4_720p,repair_v2_1080p,repair_gi_control,repair_emission_control}, repair_native_oracle.json, repair_gi_pair.json, repair_emission_pair.json, repair_asset_audit.json. Final restored Release build succeeded; BVG selftest 43 cases and six targeted CTests passed. No commit/push performed.
