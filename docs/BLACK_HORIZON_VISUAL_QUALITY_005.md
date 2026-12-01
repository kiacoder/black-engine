# Black-Horizon visual quality pass 005 — Cumulus morphology and GPU timing baseline

**2026-11-24 | experimental opt-in | local/uncommitted**

## Implementation

Added independent cloud.density.cumulus v1 with the same eight validated parameters as cellular: radii XYZ, peak density, extinction/m, shape blend, gradient detail strength, cellular strength. Seven compact normalized ellipsoid lobes form a wide condensation deck, side billows and taller rising turrets. Flat-base smoothstep over normalized Y [-.67,-.53] is applied after erosion, blended by shape strength. Shape blend zero reproduces the cellular provider with shape blend zero. Existing gradient and cellular functions refactored into reusable detail transforms; old provider formulas preserved. HLSL/GLSL select raw morphology then apply the existing noise functions once. Uses previously reserved float 431 in the 1792-byte weather UBO for shape selection. No new RHI contract. Both view and solar rays use the selected density. CPU sunlight oracle extended to the new provider.

New run-black-horizon-cumulus-cloud.cmd wraps the animated sky-fog launcher. Profile radii 12/8/8m, peak .95, extinction .24/m, shape 1, gradient .7, cellular 1; origin (-3,12,-28)m, wind .8m/s. Uses existing broad scattering provider with albedo .99, HG g=.15, broad weight .5, authored ambient RGB .22/.25/.30 and existing Scene sun/atmosphere. Brighter authored ambient also affects surface lighting; not physical sky irradiance. No change to lighting equation or other launchers. Existing sky-lit fog profile preserved. Main Release executable rebuilt. SPIR-V synchronized and validated (52648 bytes).

## Verification

Nine focused Release CTests **9/9 PASS**, 44.55s total: CPU foundation and composition, shader sync, previous cellular tests (both APIs), new cumulus animation (both APIs), new cumulus showcase/benchmark (both APIs). Foundation adds base cutoff, turret density, wind repeatability, zero-blend identity, serialization. GPU animation checks 27 RGB probes per API against the 512x256 CPU sunlight oracle at three times, exact rewind, invalid time preservation and unchanged Scene revision. Both APIs measured t=0 T=.103444 RGB 151,154,160; t=1.5 T=.227154 RGB 141,144,151; t=3 T=.397863 RGB 149,152,157. 17912/153600 pixels changed red by >4 during motion, exact replay.

Actual 960x540 GPU captures of the same camera, volume dimensions, fog, Scene lighting and density detail parameters, changing only cellular/cumulus morphology. Changed pixels with any RGB delta >3: D3D12 19393, Vulkan 19394. New cumulus full frame max cross-API RGB channel difference 1. Inspected actual comparison: noticeably taller billowing form with flatter underside; still soft, gray-white, limited fine-scale detail; no production visual acceptance. Capture directory build/Testing/CumulusShowcase, cumulus_comparison.png. Isolated animation captures build/Testing/CumulusCloudCaptures.

## GPU timestamp baseline

New capture/benchmark fixture: hidden window, same authored stationary showcase, fixed camera/time, VSync off, verification readback disabled for timing, resize to requested output, six warmup frames per condition, 18 measured submissions, collect distinct completed nonzero frame timestamp serials. Report upper-middle sample (sorted index n/2), min/max. Not cloud-pass-only timing, FPS, interactive presentation latency, or robust large-sample benchmark. Adapter identity not logged by fixture; do not claim verified GPU model or use as cross-device/API comparison. No repeated runs or thermal controls.

| API | Resolution | Shape | Samples | Upper median ms | Min ms | Max ms |
|---|---|---|---:|---:|---:|---:|
| D3D12 | 1920x1080 | cellular | 18 | 17.2554 | 15.0794 | 19.8789 |
| D3D12 | 1920x1080 | cumulus | 18 | 17.0209 | 15.956 | 18.8508 |
| D3D12 | 3200x1859 | cellular | 18 | 30.4241 | 29.782 | 32.7004 |
| D3D12 | 3200x1859 | cumulus | 18 | 44.0883 | 33.7132 | 64.5407 |
| Vulkan | 1920x1080 | cellular | 12 | 22.5381 | 21.4973 | 23.8164 |
| Vulkan | 1920x1080 | cumulus | 12 | 23.0998 | 22.5755 | 25.0452 |
| Vulkan | 3200x1859 | cellular | 18 | 47.817 | 47.0199 | 48.491 |
| Vulkan | 3200x1859 | cumulus | 18 | 49.6791 | 48.354 | 55.6903 |

Both cumulus native-resolution medians exceed 33.33ms; 1080p medians exceed 16.67ms. No 60 FPS or 30 FPS acceptance claim. Next priority is measured performance: isolate weather pass GPU timing, record adapter identity and repeated runs, accelerate nested density evaluation (consider precomputed density texture or separately verified reduced solar sampling and early termination), preserve CPU/GPU image quality and deterministic replay. Fine structure and physically derived lighting remain open. Full registry 114 not rerun; Debug, full ALL_BUILD, native monolithic RHI and interactive launcher smoke test not claimed. Git diff --check exit 0; HEAD d85b696. No commit/push/reset/clean.
