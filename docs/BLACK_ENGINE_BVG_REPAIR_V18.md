# BVG renderer repair V18 - 2026-12-03

## V17 qualification and regressions
Fresh GI-zero native capture and FP64 full-frame direct reference passed: 2073600 samples, 2064344 unambiguous, 9256 excluded, zero mismatches, maximum scaled error .000360942, p99.9 .0000522553. This validates the BRDF and atlas sampling, not source geometry for every pixel. Review-mask delta V16 to V17: sharp boundary 675 introduced/524 removed; dark ridge 94/15, of which 90 newly flagged centers darkened; contact 51/2. Masks are diagnostic, not physical defect classification. V17 remains experimental.

## GI contact chart audit
915 matched GI-dominated/mixed pairs, 1710 unique receiver pixels, 1703 chart receivers, 900 same-chart pairs and 15 chart-boundary pairs. Independent chart lookup matches native indirect radiance (max scaled error .0000196746). Reintegrate at receiver chart-plane position with the exact existing regional GIW8 probe model, 64 and 256 samples. On 900 same-chart pairs mean absolute interpolation contrast error .075642, 259 >.02; quadrature error .009027, 107 >.02. This isolates numeric approximation error in the existing model, not ground-truth physical GI or a complete source geometry certificate.

## Bounded chart refinement
New tool bvg_refine_surface_charts.py preserves all chart bounds, face ordering, source and light metadata, and unselected irradiance records. Refine whole charts 43,50,54,56 from 12x14,49x134,80x139,55x128 to 23x27,57x154,112x195,80x186. 256 samples rather than 64 on refined charts. Total 239998 -> 261223 texels, 4186108 bytes, under existing 262144 texel/4400000 byte bounds. 145 unchanged charts verified byte-identical; original field untouched. No runtime shader changes. Optional --refined-charts / --bvg-refined-charts requires mesh charts and selects the separate field.

CPU chart-only counterfactual against 256-sample receiver reference:
- 293 same-chart pairs on refined surfaces: mean absolute contrast error .204742 -> .081912 (-60.0%), p95 1.097969 -> .447582, over .02: 191 ->126.
- All 900 same-chart pairs: mean .075509 -> .035521 (-53.0%), over .02: 255 ->190.
- Archived V12 full-image CPU preview: GI-only review candidates 5486 ->5414; contact 1889 ->1877; spikes 145 ->135; bright ridge 2997 ->2986; dark ridge 5343 ->5320; sharp boundary 14315 ->14331 (regression). Direct-only unchanged 26688, negative GI zero. Preview is not native evidence, selected charts were derived from the same diagnostic sample; holdout views still needed.
- Bake completed in 53.94s. Release capture build succeeded; 70 BVG selftests, 15 selected CTests, diff check passed. Native V18 capture blocked by strict GPU preflight (72.55C/71%, 72.23C/94%); no GPU performance or image quality claims. No commit/push, no promotion, no threshold relaxation.

Evidence under artifacts/visual_guardian: v17_native_direct_oracle_1080p.json, v17_local_metric_zero_1080p, v18_v17_review_mask_delta_1080p.json, v18_gi_contact_chart_audit_1080p.json, v18_refined_chart_contact_preview_1080p.json, v18_refined_chart_cpu_preview_1080p. Field and bake report under artifacts/project-horizon/analysis/gi_quality_v31_operations_repaired/surface_mesh_refined_runtime.{field,json}. Checkpoint artifacts/bvg_v18_chart_refinement_checkpoint.

Next: native 720p/1080p refinement captures and matched GI-zero, verify exact unchanged regions and independent chart interpolation. Investigate held-out camera views, 15 chart transitions, source-geometry visibility accuracy and adaptive resolution. Keep V12 preferred; V16 preferred compact experimental reference.

## Follow-up native validation
Completed in [V19](BLACK_ENGINE_BVG_REPAIR_V19.md); GPU preflight no longer blocks this experiment.
