# Black-Horizon visual quality pass 007 — Cached cloud density

**2026-11-24 | experimental opt-in | local/uncommitted**

Implemented a CPU-baked normalized cumulus density atlas. 96 cubed density nodes in 8x12 tiles of 96x96, linear RGBA8 red-channel density, 768x1152, 3,538,944 bytes (3.375 MiB logical payload, not measured committed VRAM). Bilinear hardware sampling in XY and explicit interpolation between two Z slices. Finite normalized support. Same atlas sampled along view and Sun rays; extinction, peak density, placement, advection, radii, lighting and bounds remain independent. No native 3D texture claim. Cache key uses shape blend, gradient strength, cellular strength; cached cumulus only, other providers use procedural path. Shape changes rebuild synchronously; upload through existing material image upload, old resource retired through native device resource lifetime mechanism. Imported FrameGraph read dependency with initial ShaderRead. Exact four-binding weather layout (HDR t3, UBO b5, depth t7, atlas t8) accepted by native D3D12/Vulkan. Reference shader uses already-readable scene color in unused slot when cache disabled. Prior 24/12 solar sample choices preserved.

## Measured results

Main Release executable and focused tests built, GLSL/SPIR-V synchronized (55172 bytes). Focused 10/10 PASS in 60.41s: foundation, shader sync, live fog both APIs, prior fast cumulus both, cache A/B benchmarks both, cached cumulus animated oracles both. CPU atlas test validates dimensions, quantized node accuracy, tile addressing and rejection of invalid parameters. Cached animation uses unchanged CPU reference tolerance and exact replay. Both APIs center RGB 151,154,160; 141,145,151; 149,152,157 at t=0/1.5/3, 18152/153600 red-channel pixels changed >4 across motion, exact rewind.

RTX 4060 Laptop GPU confirmed by both benchmark runs. Reference/fast/fast/reference sequence, 8 warmup frames then 28 submissions, distinct completed GPU timestamps (25 per D3D12 run, 26–27 per Vulkan run). Both conditions use 64 view and 12 solar samples. Readback off during timing. Two run medians per condition in ms:

| API/resolution | Procedural frame | Cached frame | Procedural weather | Cached weather |
|---|---|---|---|---|
| D3D12 1080p | 9.27539,10.921 | 2.2241,2.33062 | 9.1392,10.6107 | 2.08589,2.17702 |
| D3D12 3200x1859 | 20.6264,25.4095 | 4.26189,4.26291 | 19.8226,24.9928 | 3.70893,3.7079 |
| Vulkan 1080p | 13.3149,13.9543 | 2.17517,2.21306 | 13.0018,13.8384 | 2.03715,2.06298 |
| Vulkan 3200x1859 | 28.9204,28.797 | 4.58422,4.66605 | 28.5305,28.3772 | 3.95997,4.12336 |

960x540 same-scene comparison: max RGB difference 4 on both APIs, six pixels >3 per API, MAE .00336677 D3D12/.00336034 Vulkan (0..255 scale). Actual capture pairs in build/Testing/DensityCacheCaptures; cached animated frames in build/Testing/CachedCumulusCloudCaptures. Numerical image quality, not visual signoff. Initial CPU generation/upload excluded from warmed GPU timings, no interactive FPS guarantee, no broad scene/thermal verification. Git diff --check exit 0. Next measure first bake and shape edits, explicit cache replacement/resize lifecycle, near/inside-cloud and higher extinction, higher-resolution comparisons and adaptive/temporal work. No commit/push/reset/clean.

**VQ007 native QA closeout:** Both full native Release RHI CTests passed (D3D12 22.95s, Vulkan 12.13s), 12 distinct tests passed across batches. 122 registered CTests, not full sweep; Debug/ALL_BUILD and interactive launcher not independently smoke-tested. git diff --check exit 0, HEAD d85b696. Existing intermittent native teardown issue not declared resolved. Launcher run-black-horizon-cached-cumulus.cmd added.
