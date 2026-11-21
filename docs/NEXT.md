# Black-Mesh — post-1.0 engineering options

**2026-11-21 active continuation:** The immediate whole-engine next task is **Horizon One H0.1C.3**: multi-resource graphics snapshots (two sampled textures plus a descriptor-backed frame/light constant buffer), D3D12/Vulkan GPU-pixel tests, full Debug/Release regressions. See [scope charter](BLACK_HORIZON_V1_SCOPE_CHARTER.md) and [checkpoint](REPOSITORY_CHECKPOINT_2026-11-21.md). The Black-Mesh options below remain valid parallel/post-v1 work, not the current active next task.

**Date:** 2026-11-20
**Current accepted milestone:** Black-Mesh 1.0 static virtualized geometry — complete.
**Current product version:** Black-Mesh **v1 / 1.x**. Do not infer a v2 label from post-1.0 work.
**Active optimization track:** CPU-GPU architecture rewrite **18% complete / 82% remaining** after BM-CPU-05.

The items below are **post-1.0 extensions**, not unfinished requirements that reduce the accepted 1.0 completion percentage. Black Engine may also broaden into Black-Horizon/lighting, materials/shading and editor work while Black-Mesh remains a stable modular subsystem; pausing deep Black-Mesh work does not close or renumber it.

## Highest-value next work

1. **Broader asset ingestion**
   - Add glTF/GLB for modern static assets and, later, skeletal data.
   - Consider FBX only if a licensing/dependency strategy is explicit.
   - Add MTL/PBR material-parameter ingestion instead of OBJ material-name IDs only.
   - Grow the imported corpus with CAD, photogrammetry and difficult real-world topology.

2. **Material/shading integration**
   - Consume resident normal/tangent/UV/material sidecars in the production renderer material path.
   - Add material batching/resolve policies that preserve virtual-page locality.
   - Validate image quality and overdraw under multi-material assets.

3. **Animated deformation**
   - Use the already-resident joint-index/weight streams for a skeletal deformation path.
   - Define how deformed bounds interact with page selection, occlusion and error guarantees.
   - Keep this separate from the completed static-mesh 1.0 contract.

4. **HZB cleanup and optimization**
   - Replace the D3D12 copied-depth buffer SRV compatibility path with a direct texture-SRV or other driver-independent implementation.
   - Remove the D3D12 readback-heap compatibility residency reserve once equivalent stability is proven.
   - Profile HZB build/query cost at higher resolutions and larger unique-data scenes.

5. **Unique-geometry scale**
   - Add 10M+ **unique** triangle acceptance scenes, not only effective shared-static instances.
   - Measure preprocessing time, peak RAM/VRAM, streaming bandwidth, page churn and steady-state frame cost.
   - Add representative high-detail scanned/photogrammetry assets when licensing permits.

6. **Fair competitor comparison**
   - Design a paired Unreal Nanite benchmark only after equivalent assets, camera paths, quality settings and hardware are controlled.
   - Publish raw methodology/results before making parity or superiority claims.

7. **Vegetation and thin geometry**
   - Treat foliage, alpha-tested geometry, wind and vegetation-specific LOD as a later Black-Mesh phase with its own correctness rules.

## Verification rules

- Keep builds/tests serial on THINKCOCO unless a specific test explicitly proves parallel safety.
- Run focused D3D12/Vulkan tests after RHI/shader/renderer changes.
- Run full Debug and Release CTest before accepting a new milestone.
- Preserve fail-open behavior for optional occlusion and speculative streaming.
- Keep benchmark claims tied to raw logs and exact workload scope.
- Do not count disabled tests as passes.

## Publishing rules

Black-Mesh 1.0 completion does not authorize Git commit/push, repository visibility changes, GitHub Pages or a public release. Those actions require explicit user approval.
