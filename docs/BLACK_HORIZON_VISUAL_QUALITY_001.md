# Black-Horizon visual quality pass 001 — Planet boundary radiance

**2026-11-24 | local/uncommitted | visual-priority deviation from H3.6B-015**

The user's interactive screenshot showed a diffuse gray cloud, flat material showcase and black lower hemisphere. Visual acceptance is explicitly pending despite prior numerical weather tests. Prioritize actual appearance before adding further weather feature breadth.

## Implemented correction

The black lower hemisphere was principally an omitted optical boundary condition: sky-view integration terminated at the solid planet, but did not add direct ground reflection. At near-zero ray length the shader and CPU oracle returned black. The existing ground albedo was already used by the multiple-scattering approximation, but not the visible sky-view boundary.

Updated both native sky-view shaders and the full/LUT CPU sky-view references to add view-throughput-weighted Lambertian direct reflected solar radiance at a planet intersection:
L_boundary = groundAlbedo * max(dot(normal,sun),0) * solarTransmittance / pi.
Project the rounded intersection to the physical sphere before evaluating transmittance. Very short volume segments skip the volume march but still evaluate the boundary. The LUT reference and GPU sample the existing transmittance LUT; the full CPU reference uses direct numerical transmittance. Night-side direct reflection and zero-albedo ground remain zero. This is a homogeneous planetary optical boundary, not terrain geometry, a screen-space gradient, shadow caster, ground texture or a substitute for scene environment lighting. Indirect ground irradiance is not added in this slice. Default sky-view behavior changes intentionally to correct the missing boundary.

Added tools/compile_atmosphere_skyview_shader.py to regenerate/check canonical GLSL, SPIR-V and embedded array. Vulkan regenerated and validated, 20888 bytes, check SYNCED. Main Release black_engine executable rebuilt. CPU tests verify daylight, night, absorbing ground and LUT approximation; gallery tests now require nonblack daylight lower corner in actual swapchain readback.

## Evidence

- Release focused CTest **11/11 PASS** in 62.21s: atmosphere CPU, both original showcase renderers, both live fog, both Scene-lit fog, both gallery, both sun-cloud tests.
- At physical surface, unit-Sun CPU ground RGB (0.029946,0.0276331,0.024284), LUT approximation (0.0299102,0.0275557,0.0241544).
- Real 960x540 gallery lower corner (8,532): prior D3D12 RGB (0,0,0), new D3D12 and Vulkan (39,36,30).
- New gallery baseline cross-API full-frame max absolute RGB channel difference 1.
- Inspected actual before/after captures. Flat dark brown lower hemisphere replaces the black void; this is more correct boundary radiance but still not a convincing landscape. Original baseline PPMs preserved in build/Testing/HorizonBefore; actual capture comparison horizon_comparison.png in same directory. New gallery PPMs in build/Testing/WeatherCaptures. Old PNG gallery contact sheets have not been regenerated in this slice.
- Git diff --check exit 0, HEAD d85b696. No full registry/Debug/ALL_BUILD/native monolithic RHI retest claim.

## Next visual gates

Cloud density and lighting **not changed in this slice**. The current six-lobe density still appears as a soft gray blur. Next implement controlled multiscale world-space coherent noise/erosion provider (Perlin-Worley style, validated CPU/GPU density and optical parity), improve cloud energy/lighting approximation and preserve finite support. Use repeatable interactive camera/sun captures at multiple scales and day/night, measure GPU cost, and seek actual user visual acceptance. Do not paper over problems with procedural terrain or arbitrary screen-space color. Joint fog/cloud optics (original H3.6B-015 plan) remains pending; prioritize visual correction. Existing intermittent D3D12 teardown remains unresolved.

No commit, push, reset, clean or unrelated process termination.
