# Visual repair V3 — native thin glass and planar reflections

Date: 2026-12-02. Opt-in diagnostic Vulkan path. Original renderer preserved.

## Changes
The Station 04 v63 scene contained 34 alpha-blended assets omitted by the deferred capture: 16 windows, 10 monitor covers, 8 solar covers. --glass now uploads and rasterizes these into two RGBA16F planes (tint/opacity and normal/roughness) and D32 nearest glass depth, then composites into a separate RGBA32F HDR texture after opaque lighting. Uses exact unpolarized dielectric Fresnel for IOR 1.5, approximate parallel thin-pane transmission and authored opacity/tint as weak absorption. Bounded screen-space reflection ray march against opaque HDR depth, roughness footprint, neutral transmission fallback on misses. Rejects opaque-occluded glass. No multi-layer blending, curved refraction, full material IOR/thickness import, transparent shadow transport, or GI claim. Five-binding Vulkan ABI. First native attempt rejected fragment MRT output count; registered actual glass MRT shader and scene-material ABI, rebuilt and passed.

--glass-planar additionally selects the most visible X-aligned window group by pane center projection (Station asset-path scoped classification), renders the actual opaque scene from a reflected camera at half resolution, clips fragments to the viewer side of the window plane, and uses that radiance for matching window surfaces. Other glass retains SSR. Plane selected x=9.53 m, four pane centers. Mirrored camera horizontal axis corrected at sampling. Reflected forward shading is direct-only and currently lacks shadowing, emissive texture contribution and GI; reflection projection, clipping, multilayer and temporal stability need further independent qualification. No production integration. Timing uses existing distinct diagnostic scopes.

## Evidence
RTX 4060 Laptop GPU, native Vulkan, 16 authored lights, 2,635,722 opaque source triangles, 117 opaque draws, all 34 glass draws submitted, 80 frames/run; 48-frame medians.
| Mode | Glass raster ms | Composite ms | Planar raster ms | Visible glass pixels | Reflection-effect pixels |
|---|---:|---:|---:|---:|---:|
|720p SSR|.017040|.085808|0|53848|17285|
|720p planar|.012864|.092496|1.220080|53848|52731|
|1080p planar|.019888|.257888|1.313328|121111|118945|
Reflection-effect count denotes pixels differing from the CPU thin-transmission-only estimate, not independently instrumented ray hits. At 720p two fixed window ROIs have 36851 visible pixels: SSR effect 1126, planar effect 36572. Opaque HDR byte-identical across matched 720p modes. All three native verifiers passed: finite nonnegative HDR, depth preserved, zero changes to unambiguously nonvisible pixels, glass normals unit within tolerance. 720p planar texture 137222 covered samples of 230400; max radiance 11.446307. Actual PNGs inspected: window reflections become visible, monitor glass retains SSR, but exterior trees/terrain remain poorly illuminated and the reflected scene is direct-only. No claim of photorealistic glass or complete visual repair.

## Validation
Release builds and five new fragment shader SPIR-V validations passed; 13/13 focused CTests in 8.71s, git diff --check passed (line-ending warnings). Highest sampled GPU temperature 77.51 C; final 70.34 C / 7%; no thermal stop. Guarded runner supports -Glass and -GlassPlanar. Source checkpoints and original captures preserved. No commit/push. Evidence: artifacts/renderer_visual_repair_v1/{720p_glass_retry,720p_glass_planar,1080p_glass_planar}; each deferred.png is post-glass composite, opaque.png is same-capture control. 720p planar_reflection.png shows raw reflection view. Next: Black Horizon GI/environment integration, exterior shadow/foliage repair, reflected light transport, robust material and multi-plane support, optimization and cross-backend qualification.
