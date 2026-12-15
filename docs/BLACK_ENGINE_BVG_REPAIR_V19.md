# BVG renderer repair V19 - 2026-12-03

## V18 native qualification
Native Vulkan 720p and 1080p captures with --refined-charts and V16 compact-plane direct policy. V17 local metric remains excluded to isolate GI. All eleven compared geometry/light/shadow/camera input buffers identical to V16 at each resolution. Refined field validated by native ABI; 261223 texels, 4186108 bytes.

| Metric | 720p | 1080p |
|---|---:|---:|
| Native GPU summed-pass median ms |7.413040|10.917632|
| p99 ms |8.403874|12.184286|
| Base gates passed |61/68|59/68|
| Refined chart receivers |6736|15203|
| Changed opaque HDR pixels |6465|14602|
| Changed opaque HDR pixels outside refined charts |0|0|
| Max absolute chart-delta prediction error |2.04051e-5|1.53191e-5|
| Peak sampled GPU C |65.12|67.76|

Both chart-delta audits pass. Matched 1080p GI-zero native control captured; independent lookup 219513 extra-chart receivers, zero scaled errors >.003, max .0000935995. Native direct reference 2071200 unambiguous, 2400 excluded, zero mismatches, max scaled error .000610820. Attributed cross-resolution report 59/70 checks passed, 11 failed; 1080p timing gates remain unmet. Full-frame screenshots and enlarged cart crop inspected via v18_native_review_1080p.png; no claim that all visual defects are fixed.

1080p compared to V16: bright 3404->3393, dark 5767->5744, sharp 15009->15025, contact 2292->2280, spikes 164->154. At 720p contacts 1374->1389, spikes 50->46, sharp 7386->7387, bright 1467 unchanged, dark 2607->2606. GI-only 1080p 5414, direct-only 27353 under compact sun policy. Prior V12 CPU preview differences in these masks exactly reproduced for the five metrics above at 1080p (absolute counts differ by sun policy). No promotion: quality and performance unresolved. V12 remains preferred overall.

## Oriented GI transition audit
All 15 previous chart-boundary pairs (22 unique receivers) match opaque triangles of teal.glb, flat triangle 1519 and bevel triangles 1520/1521. Geometric angle ~10.9 degrees. Source depth matches <0.1mm. New oriented regional integration uses source geometric normal for ray origin and shading-normal squared weights over six probe lobes, 256 finite-support samples. Matched V18 GI-zero subtraction and chart delta provenance checks pass. Native mean absolute contrast .373025; oriented reference .373280; all 15 reverse sign. Mean absolute difference .746305. Bevel underlighting relative to the chart-consistent regional model is a specific numerical transport inconsistency, not proof of physical ground truth. Do not extend flat charts onto bevels or globally brighten. Next implement bounded oriented surface coverage or consistent fallback with independent model validation and holdout camera views. No renderer change for this transition yet.

## Tooling
New chart-delta-audit, gi-transition-audit (optional numba), two default unit tests and one optional analytic oriented integration test. 72/72 default BVG tests and 1/1 optional test passed; 16/16 selected CTests, git diff --check pass (CRLF warnings). New package BVG 4.8. No new full native suite, non-Vulkan qualification, commit/push or threshold changes.

Evidence under artifacts/visual_guardian: v18_refined_charts_{720p,1080p}, v18_refined_charts_zero_1080p, v18_chart_delta_audit_{720p,1080p}.json, v18_native_chart_oracle_1080p, v18_native_direct_oracle_1080p.json, v18_attributed_1080p, v18_native_review_1080p.png, v18_chart_boundary_geometry_1080p.json, v19_gi_transition_verified_1080p.json. Checkpoint artifacts/bvg_v19_transition_audit_checkpoint.
