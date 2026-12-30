# Black Horizon v19: geometry-aware local reflections

Experimental static Vulkan field variant (GIW7). Nearest-hit software BVH traversal reuses the world GI geometry and two reserved triangle words for RGB8 diffuse and emissive colors. Field size remains 9,721,568 bytes for 132,084 triangles. The packer checks matching geometry, triangle material IDs, free lanes and finite unit-range color values. Original geometry, lobes and masks are unchanged. Static field binding is restricted to v59_cable_quality, Vulkan and certified GI mode; live GI and fast unknown modes are rejected. Reflected hit shading uses coarse probe irradiance and existing local-light evaluation. Sky cubemap fallback on miss, exhausted traversal or rough surfaces. This is not textured secondary shading, roughness convolution, dynamic-scene reflection, hardware RT or final reflection quality.

Validation: four Vulkan SPIR-V variants compile and validate; native Release build and GI atlas GPU suite passed. Reflection-off 1080p output exactly matches v18. First reflection-on capture hit a null-device access in the initialization guard; fixed to check the requested API before device creation, rebuilt and captured successfully. Three real before/after views inspected. Small localized visible changes, concentrated on monitor glass, window frames and metal; amplified difference images reveal some sharp/speckled changes and do not represent final image quality.

| View | Changed pixels | Max channel delta | Mean absolute channel difference |
|---|---:|---:|---:|
| 1080p main | 123663 | 124 | 0.0771 |
| 720p angle 1 | 77349 | 32 | 0.1937 |
| 720p angle 2 | 108614 | 46 | 0.1889 |

Difference metrics show the effect executes, not accuracy or visual fidelity. The normal scene is mostly rough, so no dramatic mirror-like change is expected. Reflection runtime performance, full DX12 implementation, independent nearest-hit oracle, roughness filtering and moving geometry qualification are outstanding. Keep opt-in. Next: dedicated reflective test scene and ray hit/radiance reference, then roughness-aware reconstruction and temporal stability. Previous generator, field header, renderer, capture script and executable saved under analysis/gi_quality_v19_reflection_checkpoint. No commit/push.

Captures: cinematics/gi_quality_v19_reflection_on_fixed/1080p.png and comparison.png; cinematics/gi_quality_v19_reflection_angles/comparison_0.png and comparison_1.png.

## Reproducing the image counts

Use the corrected main-view `v19_reflection_on_fixed` image and the matching off image. Count a pixel once if any RGB channel differs, then average absolute differences over all RGB channels including unchanged ones. The saved images reproduce all three rows above. The [next reflection study](BLACK_HORIZON_QUALITY_V20_REFLECTION_VALIDATION.md) adds an independent CPU oracle and a smoother floor.
