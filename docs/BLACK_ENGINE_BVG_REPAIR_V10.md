# BVG renderer repair V10 - 2026-12-02

Rejected opt-in experiment; V9 remains the preferred experimental candidate, default unchanged.

## Implementation
- --metric-bias (native --bvg-metric-bias) requires area lights. Encoded as areaPolicy.x=2, existing policy x=1 unchanged.
- Convert receiver-plane-corrected normalized depth to face-axis metres, subtract 5mm (near-plane clamped), convert back. Shared deferred and reflected shader implementation.
- Independent FP64 direct-light reference updated for policy. CPU synthetic checks at 1, 2, 4 and 8m: 2mm self-intersection tolerated, 2cm blocker correctly occludes. 17 standalone tests, 5 targeted CTests and Release build pass. No native full oracle for rejected candidate.

## Native 720p
80 frames, temporal/motion passes. 58/66 checks, versus V9 59/66.
Median 7.290976 ms, p99 7.741675 ms, pacing 1.05766. Peak sampled GPU 72.75 C.
Bright ridge 1696 -> 1806; dark ridge 2933 -> 3051; sharp boundaries 7876 -> 8470; chromatic 188 -> 188; acne 0 -> 8; contact 1679 -> 1717; spike 77 -> 85; underlit 7 -> 7. Native image inspected. Lower fixed physical bias alone is insufficient with existing receiver-plane approximation and raster resolution. Do not promote.
Evidence: artifacts/visual_guardian/v10_metric_bias_720p; checkpoint artifacts/bvg_v10_metric_bias_checkpoint.
No thresholds relaxed, no commit/push. Next: isolate sampled caster/receiver depth residuals at the new acne locations, determine numerical/geometry error bounds, improve shadow filter and receiver-plane reconstruction; retain V9 reference.
