# Black Horizon v21/v22: cinematic bloom and temporal reconstruction

- Optional native filmic HDR bloom: 17-tap exposed bright-pass gather; Vulkan capture and HLSL compilation passed. The 1080p comparison changed 58,932 pixels, mostly near bright sources. Sparse-ring artifacts and isolated large differences remain; not a final bloom pyramid.
- Temporal reconstruction: native Vulkan fullscreen pass after weather HDR and before tone mapping; two persistent RGBA32F histories pack linear HDR RGB and device depth in alpha. Matrix-based static-world reprojection, per-tap linear-depth rejection, YCoCg neighborhood clipping and reactive luminance weighting. No projection jitter, per-object motion vectors or reactive material masks yet.
- Five independent synthetic native GPU cases pass: disabled/valid history, disocclusion, offscreen rejection and neighborhood clamp. The test initially exposed a 256-byte UBO ABI mismatch; padding fixed it.
- Native renderer build passed. Static 1080p four-frame history progression: reset, reuse, reuse, reuse. The actual 720p fourteen-frame dolly/hold/camera-cut scene sequence passed with GI and local reflections; startup and cut frames are pixel-identical to the no-history render.
- Explicit scene revision, projection, resize and camera-cut invalidation; live GI and unsupported backend combinations rejected. Still experimental: camera-only reprojection is not complete TAA; moving-object temporal quality, DX12, resize GPU regression and temporal ground-truth quality/performance qualification remain open.

## Motion diagnostic (frames 1-7; difference vs unfiltered output)

| Metric | Original temporal | Reactive temporal |
|---|---:|---:|
| Peak RGB channel delta | 226 | 51 |
| Mean RGB absolute delta | 0.651368 | 0.489637 |
| Pixel-frame differences above 32 levels | 10165 | 40 |

These are differences from the no-history render, not ground-truth aliasing error. The reactive version reduces severe color changes while retaining temporal filtering. At the camera cut (index 11), history resets and the output matches the unfiltered control. History resumes for frames 12 and 13.

## Paired 720p GPU timing (48 measured frames/run; reflections disabled)

| Pair | Off median ms | On median ms | Delta ms |
|---|---:|---:|---:|
| 1 | 26.745 | 26.878 | 0.133 |
| 2 | 26.840 | 27.074 | 0.233 |

Total frame cost remains far above 8.33 ms. The temporal pass is opt-in. Projection jitter must be reconciled with existing GI, lighting, shadow and atmospheric reconstruction before enabling it. Reduced-resolution reflection dispatch is not implemented. Captures: cinematics/gi_quality_v22_temporal_reactive/comparison_07.png; cinematics/gi_quality_v21_bloom/comparison.png. Source checkpoints are preserved. No commit/push.

## Reproduction details

Compare each filtered frame to the same numbered unfiltered frame. For indices 1 through 7, count a pixel-frame once when its largest absolute RGB channel delta exceeds 32. The saved sequences reproduce 10,165 and 40 such events. Both sequences match the control exactly at indices **0 and 11**. Index 11 is the cut, not the last stored frame (13).

From the local `gi_quality_v22_temporal_perf` CSVs, the unrounded differences of medians are 0.133264 and 0.233424 ms. See the [resolve shader](../engine/shaders/black_horizon_temporal_resolve.frag) for the history test.
