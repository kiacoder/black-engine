# BVG V45 - 2026-12-05

Paired V44 frame-accounting audit (56 non-readback frames 8..63). Main full command median 9.655328ms; diagnostic forward 1.770224ms; per-frame subtraction estimate 7.889792ms; render pass median sum 7.873136ms; signed whole-minus-all-scopes median residual .032208ms (not an independent pass). Main production-like pass medians geometry 1.7425ms, GI queue 2.3264ms, lighting resolve 1.1339ms, planar reflection 1.9996ms, visibility .2021ms, glass raster .0180ms, glass resolve .2443ms, filmic .1986ms, axis .0077ms, fused emission included in geometry. Side full 6.667968ms, forward 1.294992ms, estimate 5.372544ms. Close full 7.212768ms, forward 1.329824ms, estimate 5.888144ms. Guardian sum uses a distinct window and excludes forward. Source confirms forward pass produces isolated plane4, not consumed by deferred rendering, glass or filmic; final full readback retains it. No shader/renderer change. Evidence v45_frame_budget.json. V46 directly measures deferred path by skipping duplicate diagnostic on nonfinal frames. Distinguish workload scope from renderer acceleration.

## Why the totals differ

The local V45 summary gives four different main-view quantities over 56 frames.

| Calculation | ms |
| --- | ---: |
| Median of total command time minus diagnostic time, paired per frame | 7.889792 |
| Difference of the two independently reported medians | 7.885104 |
| Median of per-frame render-scope sums | 7.858080 |
| Sum of individual render-scope medians | 7.873136 |

Only the first estimate preserves each frame’s total and diagnostic pairing. Even that estimate includes any remaining overhead. Use a diagnostic-disabled capture for a direct measurement.
