# BVG renderer repair V11 - 2026-12-02

Optional receiver-plane normal recovery; V9 remains the faster experimental reference. No default change.

## Root cause and repair
tools/bvg_shadow_bias_audit.py traced all eight V10 acne candidates to the building shell. All had zero reconstructed geometric normals because the paired depth sample crossed a discontinuity. Twenty-eight changed taps (including repeated taps) hit the same source instance; maximum mesh/atlas face-depth disagreement 0.0907403mm, exact receiver plane/atlas gap 0.129757mm, uncorrected plane error 21.2418mm. Opposite one-sided neighbor recovery has true-normal absolute dot above .9999992 for all eight pixels. This is sampled evidence, not an exhaustive caster test.
Native --bvg-receiver-repair requires area lights. areaPolicy.x=3 with metric bias, 4 without. Existing x=1/2 paths preserved. Recover opposite depth neighbor only when original quad exceeds depth discontinuity guard and the opposite sample is closer in depth. Stable rational depth difference; original rejection remains if discontinuity persists. Reflected camera uses existing geometric normals. CPU oracle independently reconstructs world differences. New synthetic parity regression case.

## Results
| Native 720p | V9 | V10 | V11 metric | V11 receiver only |
|---|---:|---:|---:|---:|
| Median ms |7.301648|7.290976|7.306736|7.538880|
| p99 ms |7.811535|7.741675|7.789817|8.330747|
| Bright ridges |1696|1806|1763|1686|
| Dark ridges |2933|3051|3016|2933|
| Sharp boundaries |7876|8470|8263|7868|
| Acne |0|8|0|0|
| Contact inversion |1679|1717|1718|1679|
| Gate |59/66|58/66|59/66|59/66|

V11 receiver-only 1080p: 60/69, median 10.709824ms, p99 12.207715ms, pacing 1.1243; V9 10.449024ms median. Bright ridges 4162->4153, dark 6737->6740, sharp 16312->16287, spike 319->317, contact 2877 unchanged. Wheel ridge and boundary ROI remain zero; vent ROI unchanged. Chromatic 627 unchanged. Visual review findings are not proven defects. Both variants retain exact temporal repeatability. Receiver-only cross-resolution passes. Metric-bias variant still worsens several review masks, not recommended as replacement. Single-run summed GPU pass timings, not end-to-end frame rate.

Independent direct oracle on matched GI-zero captures: metric+receiver at 720p 916625 unambiguous, 0 mismatches, max scaled error .000800071; receiver-only 1080p 2071200 unambiguous, 0 mismatches, max .000610820. Unchanged .003 tolerance; atlas-based shading check, not independent exhaustive raster validation. All 21 selected CTests passed after final build; actual three candidate images inspected. Peak sampled candidate temperature 67.88C. No thresholds weakened, no promotion, no commit/push. Existing unrelated build warnings remain.

Evidence: artifacts/visual_guardian/v11_bias_audit.json, v11_receiver_720p, v11_receiver_zero_720p, v11_receiver_oracle_720p.json, v11_receiver_legacy_bias_{720p,1080p}, v11_receiver_legacy_zero_1080p, v11_receiver_legacy_oracle_1080p.json. Source checkpoint artifacts/bvg_v11_receiver_checkpoint. Next: improve accurate geometry-normal availability without additional per-pixel cost, independently classify remaining terrain color seams and contact visibility; 1080p budget remains open.
