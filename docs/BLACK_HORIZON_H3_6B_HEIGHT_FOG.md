# Black-Horizon H3.6B-008 — Analytic height-dependent HDR fog

**2026-11-24 | experimental opt-in | local/uncommitted**

The existing H3.6B-007 HDR alpha coverage and sampled D32 contract is retained. The native HLSL/GLSL weather shader now integrates exponential height density along the actual clipped view-ray segment. Below the authored reference datum the density is capped at reference density; above it density is multiplied by exp(-falloff*height). Split the segment at the datum and evaluate the above-datum exponential mean from its lower endpoint. A small-argument Taylor expansion avoids cancellation for near-horizontal rays. Homogeneous zero-falloff is preserved; integration has constant work per fragment and no ray-march loop. Constant HDR source radiance remains an approximation, not physically complete scattering.

The live renderer accepts one enabled unbounded physical fog.height.exp layer (density, falloff, reference height, start, max range). It extracts camera world position using ComputeCameraState, packs falloff and camera Y minus placement origin Y and reference height in the existing 256-byte, three-slot fence-protected UBO. World units are meters. Invalid/unsupported layers still fail closed. No change to default renderer or old launchers.

Canonical GLSL/SPIR-V regenerated (7820 bytes) and source-sync CTest passed. Native live D3D12 and Vulkan tests passed, including prior sky coverage, moving camera, resize, Scene revision and new 3 altitudes x 3 screen rays with authored layer origin Y=5 and reference height=2. Each RGB channel checked against CPU analytic fog + tone-map oracle (tolerance 3). Both APIs returned identical pixels. Selected measurements:

| World camera Y | Screen Y | CPU T | GPU RGB (both APIs) |
|---|---|---|---|
| 0 | 80 | 0.258410 | 74,98,126 |
| 0 | 160 | 0.145876 | 80,105,133 |
| 7 | 80 | 0.420351 | 65,87,114 |
| 7 | 160 | 0.145876 | 80,105,133 |
| 35 | 80 | 0.911865 | 31,42,60 |
| 35 | 160 | 0.813699 | 39,53,74 |
| 35 | 240 | 0.557981 | 57,77,102 |

Live test and shader sync CTest 3/3 PASS (43.97 s). Main black_engine Release target rebuilt successfully. The separate run-black-horizon-height-fog.cmd enables a showcase-only authored density .04/m, falloff .30/m, reference Y=0, range 100m. Accepts vulkan argument; existing launchers untouched. The new launcher has not been visually approved or independently smoke-tested.

Expanded standalone native RHI test from 3 to 7 cases x 3 HDR pixels (height above/below datum, shifted start, geometry, small falloff). Initial monolithic D3D12 and Vulkan runs FAILED before the new GPU comparison because mutable HostVisible UBO did not request persistentMap. D3D12 also repeated the known intermittent shutdown access violation. Fixed fixture allocation by setting persistentMap=true, matching the live renderer; rebuild/retest required before calling native suite green. No full suite or Debug claim.

Remaining: actual showcase captures, translucent coverage policy, real Scene-derived scattering source, multiple/bounded fog volumes, volumetric clouds, teardown reliability. No commit/push/reset/clean.

**H3.6B-008 final native QA (2026-11-24):** After correcting the test-only UBO allocation to persistentMap=true, rebuilt both native RHI Release targets. Combined CTest D3D12 + Vulkan **2/2 PASS** (89.41s / 87.60s; total 177.08s). Both logs contain passing 21-sample HDR CPU oracle (7 cases x 3 pixels, RGB checked). Different fixture centroid Y across backends yields different height-dependent values; do not claim those isolated values are identical across APIs. The separate live-renderer 9-pixel tests do produce identical RGB. Shader sync + live 3/3 PASS; main Release target PASS; git diff --check exit 0. Initial UBO fixture failures resolved on retest; intermittent D3D12 teardown issue remains open. Full registry and Debug not rerun, no full interactive visual signoff.
