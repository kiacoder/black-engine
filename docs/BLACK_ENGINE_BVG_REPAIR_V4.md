# BVG repair V4 — fused material MRT
2026-12-02. Experimental Station 04 Vulkan capture only.

## Implementation
- Optional three-color attachment extension to the existing native MRT contract, independently advertised by SupportsTextureMrt3V1. Vulkan validates ordered attachment formats, count, extent, resource state, duplicate handles and shared heaps. Existing two-target shader ABI stays distinct. Other backends do not advertise the new capability.
- Generated geometric and normal-mapped material shaders write RGBA8 albedo/metal, RGBA16F normal/roughness and RGBA16F emission/leaf metadata in one depth-tested raster. Emissive texture is bound at 8, including independent texture wrap settings.
- FrameGraph models emission as a geometry output and subsequent sampled/readback input. Separate emission depth allocation and raster submission removed in fused mode. Legacy separate path retained.
- BVG timing CSV explicitly identifies fused or separate emission. Fused mode accounts for emission in geometry timestamps; zero separate duration and contradictory/mixed modes are rejected. No performance threshold changes.
- Native capture challenges invalid shader output count, wrong third target format and duplicate third attachment before valid rasterization.

## Native results
| Capture | Gate | Median summed passes ms | p99 ms | p99/median |
|---|---:|---:|---:|---:|
| frustum_720p | 59/60 | 9.241104 | 10.212377 | 1.102963 |
| fused_mrt_720p | 59/60 | 8.723472 | 9.849013 | 1.125997 |
| frustum_1080p | 60/63 | 13.049520 | 27.839358 | 2.135405 |
| fused_mrt_1080p | 60/63 | 13.197504 | 20.318438 | 1.508620 |

All eight final buffers byte-identical to matched frustum references at both resolutions, including the emission buffer; all visual, optical, temporal, motion, reference and scale checks pass. Inspected 1080p filmic image. 720p median improves by 0.517632 ms (5.60%); still 0.390139 ms above target. 1080p median slightly worsens; p99 improves but p99 and pacing remain failing. Historical unpaired measurements; no end-to-end frame rate claim. Peak sampled GPU temperatures 65.92C and 75.73C respectively.

Release capture and legacy geometry GPU test executables compiled; six targeted CPU/shader CTests and 45 BVG selftests passed. Legacy standalone two-target GPU test was not executed: thermal preflight twice exceeded conservative 65C limit (68.16/68.42C). Existing MSBuild, getenv and line-ending warnings remain. No production promotion, no commit/push.

## Usage
.\bvg.cmd capture --resolution 720p --boundary-gi --frustum --fused-mrt --temporal --motion --output artifacts/visual_guardian/new_run

Retain optional mode until paired repeatability and legacy GPU regression pass. Evidence: artifacts/visual_guardian/fused_mrt_720p and fused_mrt_1080p. Source backup: artifacts/bvg_fused_mrt_checkpoint. Next: legacy native test when cool, matched capture timing experiments, GI resolve reduction and readback/pacing attribution; exact geometry intersection audit remains open.
