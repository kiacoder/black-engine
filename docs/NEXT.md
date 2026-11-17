# Black-Mesh — next engineering checkpoint

**Date:** 2026-11-17
**Scope:** Black-Mesh static-mesh path only.
**Current estimate:** **~58% complete / ~42% remaining.**

## Current checkpoint

The major P0 GPU LOD correctness foundation is integrated and hardware-tested on D3D12/Vulkan: persistent atlas traversal, compacted-frontier selection, indirect drawing, malformed/capacity fail-closed behavior, multi-entity lifetime, multi-view projected-error policy, deterministic post-submit failure recovery and same-mesh immutable GPU/CPU sharing are all established.

P1 has advanced beyond position+color-only geometry. Normals, tangents, UV0 and per-triangle material IDs now have a backward-compatible sidecar contract. Clustering preserves them, QEM propagates them, material boundaries are protected and mixed-LOD seam stitching validates/interpolates compatible attributes.

Seam coverage now includes curved/non-planar paths, reversed winding, near-coincident canonicalization, multi-patch corners, non-manifold/ambiguous rejection and a simple manifold hole-loop.

## Next implementation sequence

1. **Finish production geometry quality for static meshes.** Add complex/multiple-hole and broader multi-neighbor topology fixtures, pathological slivers/quantization cases and representative real-asset coverage. Preserve transactional failure behavior.
2. **Measure production-scale memory/work.** Track atlas, shared CPU mirrors, staging/transient bytes, descriptors and resident VRAM on much larger assets. Define bounded shared-payload cache invalidation/eviction.
3. **Broaden clustering/simplification quality evidence.** Measure compactness, skinny tails, simplification acceptance, conservative error, preprocessing time and peak memory across a real asset corpus.
4. **Implement conservative HZB occlusion.** Specify depth convention, reduction rule, barriers, camera cuts and temporal invalidation; prove no false occlusion.
5. **Build the virtualized asset pipeline.** Versioned Black-Mesh payload, deterministic importer/preprocessor, page/cluster residency, async IO/upload, prefetch and eviction.
6. **Implement visibility/material resolve** with documented material semantics and the now-defined attribute streams.
7. **Build repeatable 10M+ static-mesh acceptance scenes** and capture CPU/GPU/memory/image-quality evidence.
8. **Run fair Nanite comparisons** only after the Black-Mesh path is production-complete enough for equivalent-quality testing.

## Explicitly deferred

Foliage/trees, alpha-tested thin vegetation geometry, wind/deformation vegetation policies and vegetation-specific LOD are deferred to a later Black-Mesh phase. Do not expand the current static-mesh finish line to include them.

## Verification rules

Use serial builds/tests. Prefer hidden/offscreen GPU tests. After source/shader/RHI changes, run focused D3D12/Vulkan verification and appropriate full Debug/Release suites. Keep benchmark claims tied to raw evidence and comparable baselines.

## Publishing state

The repository is being prepared for an authorized **private GitHub snapshot**. Public visibility and GitHub Pages remain disabled until the user explicitly approves publication.
