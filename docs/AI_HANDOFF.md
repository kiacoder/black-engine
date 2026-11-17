# Black-Mesh — AI continuation handoff

**Date:** 2026-11-17
**Machine:** THINKCOCO (Windows, NVIDIA RTX 4060 Laptop GPU)
**Repository:** `C:\Users\kiacoder\black-engine`
**Branch:** `main`
**Scope:** Black-Mesh first; do not expand into finishing all of Black Engine.

## Mission

Finish Black-Mesh as a production-grade **static-mesh virtualized-geometry system**. “Better than Nanite” is a research target, never a current claim; any parity/superiority statement requires equivalent assets, camera paths, output quality, hardware, warm-up, repeated measurements and image-quality evidence.

**Current reconciled engineering estimate: ~58% complete / ~42% remaining.**

Foliage/trees are explicitly deferred until later. Do not let vegetation-specific requirements block the current static-mesh finish line.

## Read first

1. `docs/CURRENT_STATUS.md`
2. `docs/NEXT.md`
3. `docs/KNOWN_FAILURES.md`
4. `docs/BACKEND_OPEN_TASKS.md`
5. `docs/MASTER_PLAN.md`
6. `docs/WORKTREE_CHECKPOINT.md`
7. `research/BLACK_MESH_FINDINGS.md`
8. `research/20-black-mesh-continuous-lod.md`

Source and tests outrank documentation if they disagree.

## Current architecture that must not regress

Black-Mesh currently has deterministic source clustering, connected topology-aware clustering, QEM parent representations, conservative geometric-error estimation, source ancestry, recursive spatial LOD, CPU reference runtime LOD, mixed-LOD seam repair, persistent multi-resolution GPU atlases, D3D12/Vulkan GPU traversal/culling/indirect draw, multi-view projected-error refinement, fail-closed capacity handling, post-submit failure-recovery coverage and same-mesh immutable GPU/CPU atlas sharing.

Mixed-LOD seam coverage includes curved/non-planar boundaries, reversed winding, near-coincident canonicalization, multi-patch corners and a simple manifold hole-loop. Ambiguous/non-manifold seam cases fail transactionally.

Optional sidecar attributes now include normals, tangents, UV0 and per-triangle material IDs. Clustering preserves them; QEM simplification propagates them; material boundaries are conservatively protected; seam stitching validates/interpolates compatible attributes. Skinning/deformation semantics remain future work.

## Verification baseline

Latest test topology registers **42 tests: 41 enabled passing, 1 disabled Intel Vulkan-iGPU test** in the accepted Debug run. Release milestone verification has also passed. D3D12 and Vulkan atlas acceptance tests are hardware-verified.

The 64×64 terrain regression contains 7,938 source triangles and preserves the established 7,938 → 4,210 first-parent result (11 identity patches, 70 reduced patches) with exact ancestry. The retained preprocessing optimization chain uses deterministic BVH pruning, cached seam boundary edges and cheaper post-entry QEM topology rebuilds.

## Immediate engineering direction

Finish remaining production geometry semantics and representative-asset coverage, then move into the virtualized asset/visibility pipeline:

- complex/multiple-hole and broader multi-neighbor seam topology;
- skinning/deformation contract (not required for the first static-only milestone if explicitly deferred);
- representative connected-cluster/QEM quality corpus;
- production-scale CPU/GPU/staging/descriptor memory measurement and bounded shared-payload eviction;
- conservative HZB occlusion and temporal invalidation;
- versioned Black-Mesh asset payload/import/preprocess pipeline;
- asynchronous page residency, streaming, prefetch and eviction;
- visibility/material resolve;
- repeatable 10M+ static-mesh acceptance scenes;
- only then fair Nanite comparisons.

## Git / publishing discipline

The private GitHub repository `kiacoder/black-engine` now exists and contains the full local history; implementation checkpoint `41ec3021a214deb61d02eea2856e939dd35e95f7` is preserved in that history. The repository must remain **private**. Pages content is prepared, but Pages is disabled and must not be enabled until explicit publication approval.

No open-source license is currently selected. Future commits, pushes, visibility changes or publication require explicit user authorization unless clearly included in the active request.

Use serial builds/tests (`--parallel 1`, `-j 1`) and hidden/offscreen test windows where possible. Never terminate unrelated user processes.
