# Renderer foundations V6.1 — independent directional shadow visibility

Date: 2026-12-02. Opt-in native Vulkan diagnostic; production renderer unchanged.

## Implementation
- --gpu-axis --sun-mask creates a bounded static 2048x2048 D32 directional shadow map using existing BEP038 depth-only raster and DirectionalShadowPageMatrixV1. 50 m projected XY coverage centered at initial eye, depth domain from fixed eye +/-100 m world AABB, 0.06 m constant depth bias. This is a room-scale diagnostic, not full scene coverage or virtualized page integration. Alpha-masked casters excluded, transparent casters excluded by existing capture. Map generated once; no dynamic caster/sun invalidation.
- Separate screen-space hard visibility pass reconstructs world position from G-buffer camera depth, samples shadow depth and writes binary RGBA8 visibility; outside-map receivers explicitly lit. FrameGraph records imported cached depth, visibility producer and PBR consumer. Clustered PBR applies visibility only to directional sun radiance, preserves original local-light loop.
- Exact seven-binding shadow resolve graphics ABI, generated shader/SPIR-V and CTest synchronization; depth, mask, matrices and timing readback plus independent NumPy verification.

## Native results
RTX 4060 Laptop GPU, Station 04 v63 720p, 128 lights, 2,635,722 source triangles, 117 opaque draws, 80 frames. Prior V5.3 unshadowed capture reused as reference. Geometry/normal/depth/forward planes, camera, original light records and axis table byte-identical.
- Shadow raster: 117 draws, 0 alpha masks skipped in this fixture, 13.985440 ms once (single measurement, not warm median).
- Visibility median GPU 0.023824 ms; clustered resolve median 0.186352 ms, 48 measured frames. No full-frame or shadow-update speedup claim.
- 921600 covered pixels; 819746 mask-shadowed, 101854 lit/fallback (6173 outside map).
- CPU FP64 depth-lookup oracle: 884755 unambiguous checks, 0 mismatches, 36845 edge/bias-near cases excluded; 4 raw disagreements, all within exclusion.
- HDR lit-region max relative error 2.2712e-7 (scale floor .1), not bit-exact across separately compiled shaders. Independently reconstructed removed sun GGX/Smith radiance: p99.9 relative error 1.3203e-6, max 8.4064e-6. All finite, nonnegative, unchanged depth. 576672 HDR pixels differ (includes small rounding differences).
- Inspected native HDR and mask PNGs: visible window-shaped sunlight patches on floor and plausible directional shadows; hard blocky edges and speckled visibility in windows remain. No GI/contact/local-light shadow quality claim.

## Validation
Release build passed. First native attempt rejected missing D32 format in visibility pipeline; corrected and rebuilt. First verifier demanded bit equality in lit region and failed; measured tiny rounding error and replaced with explicit tolerance plus independent sun BRDF oracle, which passed. Shader binaries validated, CTest 7/7 passed (CPU shadow pages, clustered, deferred lists, three shader syncs, V4 tiles), 3.26s. Git diff --check passed (LF/CRLF warnings). Existing MSBuild temporary-directory and D3D12 getenv warnings. Temperature gate <=70 C, sampled stop >=83 C; highest sampled across attempts 59.24 C, last observed 54.94 C. No thermal stop. Saved source checkpoint and evidence under artifacts/renderer_foundations_v6_1 (720p_sun_retry successful; failed attempt retained).

## Next
V6.2 filtered visibility and bias qualification, tighter depth/receiver coverage, integrate existing persistent virtualized clipmap atlas instead of single map; then independent point-light shadow visibility and V7 reduced-res GI. Full suite, D3D12 parity, dynamic invalidation and production integration remain open. No commit/push.
