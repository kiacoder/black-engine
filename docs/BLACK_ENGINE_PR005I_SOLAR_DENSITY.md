# PR005-I — solar density work elimination (2026-11-27)

Local experimental candidate following PR005-H. In canonical HLSL and GLSL solar-column compute, skip both weather octaves at full coverage; return zero before evaluating the detail octave when the partial-coverage mask is exactly zero. No change to sampling grid, midpoint count, accumulation order, optical lookup, metadata ABI, cloud detail formula, or graphics shader. This affects the existing experimental solar compute path; not a new production-default claim.

Added optional cross-build raw optical capture and comparison to black_cloud_solar_gpu_tests via BLACK_SOLAR_OPTICAL_CAPTURE (file prefix) and BLACK_SOLAR_OPTICAL_COMPARE (presence selects exact comparison instead of capture). Baseline captured before shader edit, separate API and input case files in build/pratm10-baseline. Candidate compared complete uint32 arrays against original captures, in addition to existing replay, CPU optical and receiver checks. All 12 cases exact (6 per backend, 6,651,064 bytes total), both native GPU suites passed on RTX 4060 Laptop GPU. SPIR-V validated and synchronized; offline 81-shader DXBC table synchronized. Baseline and candidate logs: build/pratm10-{baseline,candidate}-{d3d12,vulkan}.log.

Isolated GPU median milliseconds, old -> candidate (12 samples per case, one run per version; not ABBA):
- 33x33, full coverage: DX12 .029696 -> .01536; Vulkan .107104 -> .048128.
- 129x129, .65 coverage: DX12 .099328 -> .101376; Vulkan .132448 -> .133376.
- 65x65, .65 coverage, low sun: DX12 .090112 -> .098304; Vulkan .310368 -> .319328.
- 33x33, empty: DX12 .008192 -> .013312; Vulkan .007808 -> .00768.

Mixed performance; no broad acceleration claim, no production acceptance. Tiny timings are sensitive to clock/pacing noise. Candidate remains local in the experimental compute path, pending controlled repeat tests and selection/specialization if partial coverage regression persists. Main bottleneck is still joint per-pixel cloud/atmosphere transport (~50ms in prior native moving dense run), not this sub-millisecond compute pass. Next: deterministic Vulkan HDR replay investigation, exact work elimination in joint pixel shader, conservative spatial empty certificates, and matched end-to-end GPU measurements. No sample-count or resolution reduction. No commit or push.

Final focused Release regression: 6/6 CTests passed in 13.19s (both solar GPU tests, SPIR-V and DXBC sync, both native joint-ring smoke cases). Both target builds passed; existing MSB8029/C4996 warnings observed. No new native 1080p acceptance, full suite or Vulkan HDR root-cause closure. git diff --check passed.
