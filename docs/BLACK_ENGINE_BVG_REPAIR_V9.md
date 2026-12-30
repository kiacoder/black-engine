# BVG renderer repair V9 - 2026-12-02

Opt-in static scene experiment; no baseline promotion.
- 143 additional mesh-derived planar charts, 149 total, 239998 texels, 3846508 bytes, 85.625 s CPU bake. Original six charts bit-identical. Bounded sorted BSG3 chart ABI and binary search; old BSG2 supported.
- Conservative area-light early rejection and zero-visibility BRDF skip. Direct HDR max absolute change vs V8 1.4305115e-6; ten other control input files bit-identical.
- Native 720p median/p99 7.301648/7.811535 ms, 59/66 checks; 1080p 10.449024/11.484772 ms, 60/69 checks. Temporal, motion and cross-resolution pass. Matched 1080p attribution 61/72.
- Sharp boundary candidates 9824 -> 7876 (720p), 20522 -> 16312 (1080p); GI-only candidates 11901 -> 5484. Contact candidates 1621 -> 1679, 2797 -> 2877. Chromatic candidates unchanged. Direct-only candidates unchanged at 29026. No threshold changes.
- Independent FP64 chart oracle: 219513 newly charted pixels, max scaled error 9.359946e-5, p99 1.637207e-5, zero over .003. Archived CPU preview exactly predicted GI and sharp-edge counts. Both native images inspected.
- 21/21 targeted CTests passed; 19 malformed/truncated chart input cases rejected. Peak measured GPU 70.54 C. No commit/push.
- Evidence: artifacts/visual_guardian/v9_mesh_charts_{720p,1080p}, v9_mesh_zero_1080p, v9_mesh_chart_oracle, v9_mesh_attributed_1080p. Source checkpoint artifacts/bvg_v9_mesh_chart_checkpoint. Remaining contact, terrain color transitions, uncharted geometry and 1080p performance budgets remain open.

## Gate interpretation

Recounting the local per-check results gives **7 failures at 720p and 9 at 1080p**. Both reports fail overall. Fewer sharp-boundary candidates and more contact candidates can occur together. Neither count is a substitute for the complete gate verdict.
