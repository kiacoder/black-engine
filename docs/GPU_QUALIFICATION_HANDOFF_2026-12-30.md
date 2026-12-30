# GPU qualification handoff - 30 December 2026

> Historical snapshot: superseded by [final qualification](GPU_SHADOW_QUALIFICATION_2026-12-30.md) on published 02bc48e (43/43 native, 10/10 hosted push workflows plus dynamic check). The following observations and failed experiments remain unchanged for traceability.

## Published baseline versus unpublished work

Published main checkpoint [0ba84ef](https://github.com/kiacoder/black-engine/commit/0ba84efc1640e263faa9cba2c14a4504ad73ddea) contains the three terrain/foliage regression modes and documentation. Six of six triggered hosted workflows passed. It does **not** contain the experimental directional-shadow receiver changes. The following physical RTX 4060 native Windows results were collected from a local integrated candidate based on that checkpoint, not a released binary or hosted qualification. Neither GitHub issue is declared closed by this report.

## Issue #8: terrain and foliage

The original v47 scene and five 1920 x 1080 camera poses were replayed with the shadow receiver enabled, physicalfast lighting, thin glass, wide4x clipmap (512 page texels, .0625 m finest, 4 m coarsest). Only the 31 cluster flags changed in the ordinary control. Both APIs rendered 131 entities, 2,574,218 source triangles and 84 meshes; clustered mode reported 31 Black-Mesh entities. Every ordinary/clustered image was byte-exact within its API (10/10). Cross-backend masks were identical for the two geometry paths (all five symmetric differences zero).

| Camera | Cross-backend RGB MAE | Pixels with any channel difference >2 | Fraction |
| --- | ---: | ---: | ---: |
| 0 | 0.042712995 | 11,164 | 0.538387% |
| 1 | 0.002254533 | 321 | 0.015480% |
| 2 | 0.067278967 | 17,567 | 0.847174% |
| 3 | 0.017613651 | 5,176 | 0.249614% |
| 4 (historical grazing view) | 0.059658404 | 15,651 | 0.754774% |

Both ordinary and clustered paths met the original numerical limits (MAE <= .5 and <= 1% affected pixels) on every pose, 10/10. The earlier receiver-bypassed replay also had 10/10 within-API exact images and passed both cross-backend limits, including 58 affected pixels at the grazing view. This is a matched camera/geometry investigation in a local candidate with the documented lighting configuration, not an exact reproduction of the historical renderer binary. It does not qualify streamed PBR, alpha-clustered PBR, arbitrary scenes, or future shader changes. The published synthetic tests and their scope are in [Black-Mesh research evidence](../research/BLACK_MESH_FINDINGS.md).

## Issue #7: directional shadows

The local candidate used backend-reported subpixel precision, geometric and normal-derived receiver gradients, bounded curvature correction and adaptive filtered tap weighting across 16 classic/clipmap material shaders plus their derived local-light/GI paths. No globally increased bias or loosened tolerance was used. The compiler inventory passed for 734 files and 226 compiler-exact SPIR-V modules; the independently reviewed offline D3D12 archive matched 127 source/entry/profile identities, with 22 intended regenerated pixel shaders and 105 unchanged byte-exact payloads.

**Integrated native test result: 29/31.** Four flat sun-shadow fixtures, both Vulkan curved fixtures, all six terrain tests and other selected shadow regressions passed. The two D3D12 curved tests failed. All 514 exact-ray near-contact blocker pixels remained shadowed on each curved path.

| Unoccluded curved fixture | Hard-shadow changed pixels | Filtered changed pixels |
| --- | ---: | ---: |
| Vulkan classic | 0 | 0 |
| Vulkan clipmap | 0 | 0 |
| D3D12 classic | 0 | 144 |
| D3D12 clipmap | 91 | 172 |

The three D3D12 sets total 407 pixel/case combinations. Diagnostic instrumentation found inactive curvature correction in every overlap, but materially altered shader execution, so it is not definitive production-equivalent proof of cause. An explicit fine-derivative experiment in the two textured HLSL receiver functions failed both strict tests with unchanged unoccluded counts and was discarded. The prior 29/31 candidate is preserved locally for further engineering, not pushed onto main. Do not mark the issue fixed from compiler checks or the terrain replay.

## Next engineer

1. Inspect the active checkout and the local handoff/checkpoint patch; do not overwrite unrelated changes or use build artifacts from the discarded derivative experiment as final evidence.
2. Isolate D3D12's inactive curvature path; compare the exact input normals, determinants, derivatives and shadow-depth/raster behavior without materially changing execution. Avoid global bias or arbitrary thresholds. Check hard and filtered contact preservation.
3. Once the two strict D3D12 regressions pass, integrate the proven change in every relevant canonical and derived material shader, refresh the exact compiler manifest and separately review the DXBC archive and payload identities without increasing storage caps. Rebuild and rerun all 31 native tests and the shadow-enabled historical terrain replay against the actual final binary. Qualify software and physical GPU paths separately.
4. Publish only verified source, supporting test changes and corrected documentation. Keep the public issue register honest, preserve the exact status of failed checks, and verify hosted workflows for the exact published commit.

The physical-GPU run is not an FPS benchmark. Historical thresholds are not universal visual equivalence. The new documentation is not a code release.
