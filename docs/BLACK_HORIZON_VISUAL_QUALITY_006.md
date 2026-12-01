# Black-Horizon visual quality pass 006 — Solar sampling optimization and weather GPU timestamps

**2026-11-24 | experimental opt-in | local/uncommitted**

## Implementation

Added Renderer::SetWeatherFastSolarV1(bool) and BLACK_ENGINE_H36B_FAST_SOLAR=1, with a separate run-black-horizon-fast-cumulus.cmd launcher. Reference default remains 64 view samples and 24 solar samples. Fast mode preserves all 64 view samples and uses 12 solar midpoint samples, identical density providers, scene lighting, broad scattering, fog integration, and scene depth. Both HLSL and GLSL skip the solar march when direct solar irradiance is zero or scattering albedo is zero. The quality choice is encoded in the existing cloudCenterActive.w field (0 inactive, 1 reference, 2 fast); no uniform allocation expansion. This is an approximate quadrature reduction, not cached volumetric density or a physical multiple-scattering solver. No reduction of image resolution.

Added a Weather GPU timestamp scope to the native RHI scope enumeration and brackets around the actual HDR weather graph pass (including transitions and pass work). Existing native query-slot arrays scale with scope count. Benchmark now records adapter identity, distinct completed frame and weather-pass timestamp serials after eight warmup submissions, 28 timed submissions per run. Reference/fast/fast/reference order per resolution; readback disabled during timing, stationary camera/weather, VSync off. Reports upper-middle sample per run. New and prior launcher defaults remain separate.

## Actual RTX 4060 Laptop GPU results

Both API benchmark runs explicitly reported NVIDIA GeForce RTX 4060 Laptop GPU. Each D3D12 run collected 25 completed samples; each Vulkan run collected 26. Times below are milliseconds, listing the two run medians for each condition. No promise of interactive FPS, production performance, or broad scene coverage.

| API / resolution | Frame reference 24 | Frame fast 12 | Weather reference 24 | Weather fast 12 |
|---|---:|---:|---:|---:|
| D3D12 1920x1080 | 16.6195, 21.2593 | 9.54982, 11.9624 | 16.4516, 20.9029 | 9.30611, 11.8118 |
| Vulkan 1920x1080 | 24.0833, 24.9915 | 13.8134, 13.67 | 23.9177, 24.8495 | 13.6836, 13.5324 |
| D3D12 3200x1859 | 37.3053, 48.7803 | 26.4653, 27.3961 | 36.6602, 48.3123 | 25.986, 26.9353 |
| Vulkan 3200x1859 | 54.5139, 55.9924 | 32.9909, 32.3858 | 54.1247, 55.6763 | 32.5909, 32.0059 |

Arithmetic mean of two frame medians: D3D12 1080p 18.94 -> 10.76ms (43% reduction), native 43.04 -> 26.93ms (37%); Vulkan 1080p 24.54 -> 13.74ms (44%), native 55.25 -> 32.69ms (41%). These are paired-session comparisons, not comparisons with prior VQ005 measurements. Native-resolution fast Vulkan median is close to 33.33ms; maxima exceed the 30 FPS budget. No repeated-day or thermal-controlled benchmark. Weather accounts for most measured frame GPU time in this small showcase.

## Quality and QA

Same-scene reference/fast full-frame 960x540 RGB comparisons: D3D12 max absolute channel error 1, mean absolute channel error .000644933; Vulkan max 1, MAE .000636574 (0..255 scale). Zero pixels exceed three channel levels. Captures in build/Testing/SolarQualityCaptures as PPM. Numerical full-frame comparison, not user visual acceptance. Additional fast cumulus tests compare animated probes against unchanged high-resolution 512x256 CPU reference at t=0/1.5/3, tolerance 2, exact replay, invalid-time preservation. Both APIs: center RGB 151,154,160; 141,144,151; 149,152,157, respectively, identical to reference animation center probes. Motion changed 17928/153600 pixels; exact rewind. Capture directory build/Testing/FastCumulusCloudCaptures.

Release main executable, live renderer fixture and both native RHI test targets rebuilt. Shader SPIR-V synchronized and validated (53136 bytes). Initial focused 7/7 PASS (62.80s), includes shader sync, live fog, reference cumulus, solar A/B benchmarks. Additional fast animation and full native RHI 4/4 PASS (48.15s); D3D12 RHI 24.36s, Vulkan RHI 13.14s. Total 11 distinct CTests passed. Registry now 118; full registry, Debug, ALL_BUILD and interactive launcher smoke test not rerun. git diff --check exit 0, HEAD d85b696. Prior intermittent teardown issue not declared resolved.

Next: build a cached cloud density representation with measured error and lifetime/resource ownership, rather than repeatedly evaluating procedural Worley/gradient noise at each nested sample. Maintain reference path and fast preset. Verify near-camera/inside-cloud/high-optical-depth cases, more Sun angles and full-resolution quality, then longer timing sweeps and temporal reconstruction. Visual quality acceptance still open. No commit, push, reset, clean, or unrelated process termination.
