# PR005-K — opt-in adaptive joint sparse-cloud shader (2026-11-27)

Separate Vulkan GLSL/SPIR-V sparse variant derived from the PR005-J density experiment. Renderer SetWeatherJointSparseSolarV1 defaults false; selects variant only for joint solar cache on Vulkan, coverage <= .25, with valid existing solar volume and normal sun eligibility. Dense and D3D12 shaders unchanged; no resolution, sampling, or integration changes. Separate shader/pipeline handles, diagnostic weatherJointSparseSolarActive; cached optical resource key unchanged. Shader generator --check validates both variants, DXBC identity unchanged.

Nativejointsparse and nativejointsparse1080p fixture compares 5 coverage levels .15/.25/.251/.65/1 x 3 poses, exact RGBA16F, selection threshold, opt-out and low-sun fallback. Smoke Vulkan and DX12 each 15/15 exact, Vulkan 1080p 15/15 exact. Selected shader active in 6 comparisons per Vulkan fixture, none DX12. Toggle/fallback passed all 3 fixtures. Native 1080p Vulkan same-renderer ABBA, 12 measured serial-matched GPU samples/run, four warm/six drain, 96 total timing samples. Weather GPU medians ms:
.15: 38.1941 / 33.4504 / 28.9699 / 34.6557
.25: 40.907 / 36.0621 / 32.2694 / 35.5313
Frame GPU medians ms:
.15: 38.3224 / 33.5574 / 29.0561 / 34.7392
.25: 41.6408 / 36.7654 / 33.0285 / 35.6173
.15 conservative fastest baseline vs slowest optimized Weather improvement ~3.48%; .25 ranges overlap (slowest optimized slower than fastest baseline). Run-average medians suggest improvement but clock variability remains. Keep opt-in, do not promise universal acceleration or resolve previous Vulkan HDR replay discrepancy. Native D3D12 timing not performed; fallback verified at smoke resolution. Logs build/pratm12-*.log. Release build passed, shader generation synchronized. No commits/push. Next: coherent lattice reuse and joint transport hoisting, matched measurements.
Final focused CTest 6/6 PASS21.38s, including both sparse and ring smoke cases and both shader synchronization tests. Release build and diff check passed. Existing warnings remain; full suite not rerun.
