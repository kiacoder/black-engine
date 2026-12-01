# Renderer foundations v3: HDR physically based direct lighting

Date: 2026-12-01. Standalone native Vulkan fixture. The production renderer and v2 diagnostic capture remain separate.

## Implementation
- Retain v2 material G-buffer and mip filtering. Actual Station 04 v63: 117 opaque draws, 38 normal-mapped draws, 2,635,722 source triangles, 34 transparent draws excluded.
- Reconstruct camera ray in world space from the exact view basis, projection scale and Vulkan Y flip. Given D32 device depth d=A+B/distance, distance=B/(d-A), world position=eye+ray*distance. This applies to the centered perspective projection only. The forward reference instead uses reciprocal gl_FragCoord.w for distance. Both evaluate the same perspective view ray. No jitter, orthographic, reversed-Z or far-depth coverage contract yet.
- Camera/light UBO binding 7 (768 bytes, 624 bytes shader payload), 16 manifest point lights with radius and color/intensity, manifest sun direction and illuminance. GGX distribution, correlated Smith visibility, Schlick Fresnel, energy-split diffuse term, bounded inverse-square point light falloff. This is a new bounded direct-light implementation, not parity with the production Horizon light attenuation or shadows. All lights traversed in a simple loop, no clustering.
- Forward reference shades unquantized sampled materials; deferred shades stored RGBA8 albedo/metal and RGBA16F normal/roughness. RGBA32F diagnostic output RGB stores linear HDR radiance, alpha stores camera-axis distance (not opacity). Vulkan committed single-mip sampled RGBA32F now accepts optional CopySource, native readback supports 16 bytes/texel. Existing texture transitions and aligned copy rules retained.
- Fixed descriptor initialization for new non-normal-mapped variant and persistent mapped camera UBO, updated only after previous submission completion. New shader-specific material/resolve layout validators. Three generated shader permutations with spirv-val validation.
- Validation uses all captured pixels for depth/forward comparison, plus 100,000 fixed-seed samples per run for independent FP64 CPU BRDF evaluation. CPU oracle uses stored G-buffer, not unquantized original material. Position-error estimate is difference between depth-derived and reciprocal-W distances multiplied by ray length. It is not a comparison with an independently traced triangle intersection.

## Results
80 frames/run; discard first 24 and last 8, 48 measured per run; alternate forward/deferred order; waits between submissions, no readback except last frame. Two resolutions, one run each. No statistically robust repeated timing or complete frame/presentation claim.

| Resolution | Geometry ms | Resolve ms | Deferred combined ms | Matching forward ms | Mean display channel difference | Pixels >2 levels |
|---|---:|---:|---:|---:|---:|---:|
| 720p_pbr_mapped | 2.176 | 0.136 | 2.311 | 2.502 | 0.09663 | 20 |
| 1080p_pbr | 2.802 | 0.344 | 3.156 | 3.688 | 0.09733 | 50 |

| Resolution | Mean position error mm | p99 mm | Max mm | CPU max relative lighting error (denominator floor 0.1) | HDR max relative error vs forward (floor 0.1) |
|---|---:|---:|---:|---:|---:|
| 720p_pbr_mapped | 0.08354 | 2.2788 | 15.7026 | 0.00001432 | 0.07642 |
| 1080p_pbr | 0.08348 | 2.2676 | 15.3201 | 0.00001102 | 0.07628 |

Display images use the same fixed exposure 0.18, Reinhard curve and gamma approximation for both outputs. Maximum display difference 3 levels; 8-bit G-buffer quantization and half-float normal/roughness create small visible differences, especially dark textures and specular peaks. HDR max differences are not zero and not hidden by display metrics. All geometry/depth coverage and finite-value checks passed. Both resolutions visually inspected. Black windows and unshadowed pools are expected due to omission of sky, atmosphere, shadowing, emissive lighting and GI; this is not final visual quality.
CPU columns in inherited timing CSV follow execution order on alternating frames rather than fixed column order; not used for v3 benchmark claims. GPU timestamps mapped by scope are unaffected. No full repository test claim. No commit/push.

## Reproduce
Build black_scene_pbr_capture Release, run with root artifacts/project-horizon, scene artifacts/project-horizon/scenes/v63_operations_repaired/scene.txt, a new output directory beginning 720p or 1080p, resolution argument and --mips. Then tools/inspect_scene_pbr.py output_dir. Raw planes, camera.raw, timing.csv, PNGs, metrics.json under artifacts/renderer_foundations_v3. Shader synchronization tools/compile_scene_pbr_shaders.py --check. Preserve v1/v2 previous captures and source checkpoint in artifacts/renderer_foundations_v3_checkpoint.

## Final regression

Release builds and three PBR shader sync checks passed. Targeted CTest 4/4 passed in 99.00 s: FrameGraph, temporal resolve, G-buffer and Vulkan RHI. Production Station 04 1080p recapture matched v2 exactly (zero changed RGB pixels). Scoped diff check passed, line-ending warnings only. D3D12 and full repository tests not rerun.

## Next
Conservative tiled/clustered light lists, separate shadow visibility, material precision experiments, then reduced-resolution indirect lighting with depth/normal-aware reconstruction. Integrate with production renderer only after matched forward reference and capability checks. RHI-1/2 remain partial.
