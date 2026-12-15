# Renderer foundations V6.2 — continuous tent-filtered sun visibility

Date: 2026-12-02. Local opt-in diagnostic. All six native benchmarks completed successfully; see native closeout below.

## Implementation
- Existing --sun-mask retains single nearest comparison and 0.06 m constant depth bias.
- --sun-pcf uses 0.06 m bias and 16 weighted taps, mathematically equivalent to bilinear interpolation of a 3x3 [1,2,1] separable tent PCF. --sun-pcf-tight tests 0.03 m. Weights sum to 16, subtexel-continuous; out-of-map samples are lit, no clamp-induced false occlusion. RGBA8 visibility retains fractional values. No additional binding or production renderer change.
- Extended independent FP64 verifier to fractional masks, allows one 8-bit LSB for unambiguous filtered samples; checks removed sun radiance using quantized actual visibility. Existing V6.1 native capture reverified (884755 unambiguous checks, zero mismatches; 4 raw boundary disagreements).
- Added scalar independent bilinear-tent reference and 20000 randomized equivalence, continuity, bias monotonicity and constant-field checks, max abs 2.22e-16. Registered CPU test in CTest. Both shaders passed SPIR-V validation, Release build and all 8 distinct focused CTest entries passed across two runs.

## CPU replay (not native new-shader evidence)
Reconstructed filtered masks and estimated HDR from retained V6.1 native D32/G-buffer and V5.3 unshadowed HDR. 921600 pixels. Inspected both CPU previews: softer floor/window-shadow boundaries. No new GPU screenshot.
| Mode | Fully lit | Partial | Fully shadowed | Mean visibility |
|---|---:|---:|---:|---:|
| V6.1 hard native | 101854 | 0 | 819746 | .110519 |
| 6cm PCF CPU prediction | 17610 | 115504 | 788486 | .103295 |
| 3cm PCF CPU prediction | 8018 | 120450 | 793132 | .086047 |
Tight bias darkens image further; retain 6cm as baseline, not a proof of geometric correctness. Receiver-plane/slope bias, analytic caster geometry, atlas guard bands, coverage, temporal stability remain open. No GPU timing claim for filtered shader.

## Thermal gate
Initial 54.05 C idle; later native launch blocked at 85.75 C. Highest observed 88.82 C at 86% utilization; no native capture launched. After CPU work temperature decreased to 64 C but utilization 41%; retry blocked at 63.05 C / 43% by stricter <=65 C and <=25% idle gate. Chrome processes visible in compute process query, not established cause of heat. No unrelated process stopped. Guarded runner artifacts/run_v62_guarded.ps1 remains available; checks <=70 C and aborts own capture at >=83 C. Require cool/low utilization before testing. CPU preview evidence under artifacts/renderer_foundations_v6_2/cpu_preview. Git diff --check passed with line-ending warnings. No commit/push.

## Next
Native 720p/1080p hard and filtered comparison, independent mask oracle and actual timings; qualify bias against geometry and integrate persistent virtualized clipmap atlas. Keep V6.2 qualification open.

## Native closeout — 2026-12-02
All six requested sequential captures and independent verifiers exit 0. RTX 4060 Laptop GPU, native Vulkan, Station 04 v63, 128 lights, 2,635,722 source triangles, 117 opaque draws, 80 frames/run; 48 measured frames. Prior V5.3 unshadowed reference reused. GPU pass medians:
| Resolution / mode | Mask ms | Resolve ms | Partial pixels | Unambiguous checks | Raw disagreements |
|---|---:|---:|---:|---:|---:|
|720p hard|.027008|.216768|0|884755|4|
|720p 6cm PCF|.060000|.188480|115445|875743|44|
|720p 3cm PCF|.077552|.232672|120406|875723|8|
|1080p hard|.050720|.416912|0|1990814|6|
|1080p 6cm PCF|.125248|.418304|259823|1970561|122|
|1080p 3cm PCF|.121728|.416592|270913|1970534|29|
Total 8,985,600 pixel checks, 8,568,130 unambiguous, 417,470 excluded near boundaries; zero mismatches beyond tolerance in unambiguous checks. Raw disagreements beyond tolerance 213, all excluded. Max filtered unambiguous mask error one 8-bit LSB. Max independent sun radiance relative error 8.4064e-6. All six actual native HDR screenshots inspected; smoother window/floor shadows, 3cm mode darker. Retain 6cm comparison baseline; not a geometric bias accuracy claim. Static map raster single measurements 1.033216–6.298560 ms, variable, not a warm frame cost. Peak sampled GPU 76.74 C; final 64.34 C / 0%; no thermal stop. Six comparison JSONs, raw buffers and PNGs saved under artifacts/renderer_foundations_v6_2. No full-frame speedup, temporal stability, dynamic invalidation, D3D12 or production qualification claim. No commit/push. Next V6.3 persistent virtualized atlas, receiver-plane bias and geometry validation.
