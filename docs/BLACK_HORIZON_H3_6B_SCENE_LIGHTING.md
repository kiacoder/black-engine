# Black-Horizon H3.6B-009 — Scene-lit analytic height fog

**2026-11-24 | local/uncommitted | experimental opt-in**

## Implementation

Set BLACK_ENGINE_H36B_FOG=1 and BLACK_ENGINE_H36B_SCENE_LIGHTING=1 to enable the new source model. Existing fixed-source experimental fog and default renderer remain available. The new run-black-horizon-lit-fog.cmd wraps the height fog launcher with the lighting flag; accepts vulkan argument. Main Release executable rebuilt. Launcher itself not visually reviewed.

The renderer reads original SceneLightingV1 (not the already attenuated surface copy), resolves atmosphere reference altitude from the camera and applies spectral atmospheric direct-Sun attenuation once if Scene atmosphere is enabled. The 256-byte fence-protected weather UBO stores authored ambient RGB at floats 4-6, direct irradiance/(4*pi) at 24-26, fixed HG anisotropy g=0.35 at 27, normalized direction toward the Sun at 28-30. Disabled or zero-intensity sunlight contributes zero. Finite/nonnegative source values and worst-case HDR16F range checked. HLSL and GLSL evaluate normalized Henyey-Greenstein angular factor (1-g^2)/(1+g^2-2*g*dot(ray,sunDirection))^(3/2) on the existing perspective ray, with the 1/(4*pi) factor already packed in the direct coefficient. Source = authored ambient + directional contribution. Existing height optical depth, Scene HDR alpha coverage, depth reconstruction, weather target and tonemap retained. SPIR-V regenerated and validated (8868 bytes).

This is a unit-scattering-albedo, spatially constant source approximation with view-dependent phase. Atmospheric direct-Sun transmittance evaluated at camera reference altitude, not along the entire fog segment. Ambient is authored isotropic radiance, NOT physically integrated sky irradiance. No fog self-shadowing, scene shadows, local lights, multiple scattering, cloud rendering, translucent policy, or visual acceptance. Existing sky plus fog composite can still double-count atmospheric effects; not production atmospheric transport. No performance claim.

## Actual Release GPU evidence

Two new CTests renderer_h36b_lighting_d3d12 and renderer_h36b_lighting_vulkan use real hidden-window Renderer frames, four per state, Scene lighting/atmosphere edits and CPU-computed phase/attenuation/sky+fog+tone-map expectations. Both backends measured identical center RGB:

| Case | GPU RGB | CPU expected |
|---|---|---|
| Toward colored Sun (no atmosphere) | 152,129,99 | 152,129,99 |
| Away from Sun (no atmosphere) | 46,43,42 | 46,43,42 |
| Disabled Sun | 14,23,31 | 14,23,31 |
| Zero-intensity Sun | 14,23,31 | 14,23,31 |
| Daytime atmospheric attenuation | 120,93,65 | 120,93,66 |
| Nighttime planetary occlusion | 14,23,31 | 14,23,31 |

Both new tests passed, as did both prior height-fog live tests and shader sync: 5/5 Release, 36.39s total. D3D12 new test 9.12s, Vulkan 9.31s (test duration, not frame time). Main Release target PASS, git diff --check exit 0, 90 registered CTests. No full registry, native monolithic RHI rerun, Debug, or full ALL_BUILD claimed for this change. Older intermittent D3D12 teardown issue remains open.

Next: capture actual lit showcase, audit opaque/translucent alpha coverage, and implement multiple/bounded fog layers with independent CPU/GPU overlap checks. Physical sky irradiance, light visibility, spatially varying illumination and genuine 3D clouds remain separate gates.

No commit/push/reset/clean.
