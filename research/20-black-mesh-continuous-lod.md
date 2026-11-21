# Black-Mesh Continuous LOD and GPU LOD Atlas — Engineering Record

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

> **Implementation update (2026-11-17):** GPU multi-resolution atlas selection/traversal is integrated with the renderer and existing D3D12/Vulkan GPU culling/count-buffer indirect path. The CPU LOD runtime remains the oracle/fallback. Local-space atlas geometry, transform-only bounds updates, multi-view refinement and immutable same-mesh sharing are implemented. The 7,938-triangle terrain hierarchy fixture was optimized from a fresh 6,459 ms profiled Debug baseline to roughly 3 seconds while preserving tested output; current truth and exact evidence live in docs/CURRENT_STATUS.md.

**Research/implementation snapshot:** 2026-11-17
**Scope:** recursive spatial parent representations, projected-error selection, neighbor balancing, seam handling, renderer-owned CPU LOD runtime, persistent multi-resolution GPU LOD atlas construction, and the integrated GPU selection/traversal path.

## Objective

A virtualized geometry renderer cannot select independent simplified meshes per spatial region without risking cracks, T-junctions and unstable transitions. Black-Mesh needs nested representations with source-triangle ancestry, conservative geometric error, view-dependent selection, neighbor constraints and robust transitions. The current GPU traversal is integrated in the renderer; the CPU implementation remains the correctness oracle/fallback for selection and transition policy.

## Current CPU LOD pipeline

- Recursive spatial LOD merges parent groups into globally indexed levels and re-clusters merged levels.
- The reference fixture reduces 256 source triangles to 144 at LOD1 and 86 at LOD2. Eight LOD1 groups map to one LOD2 root.
- Original source-triangle ancestry is propagated through simplification. Validation checks exact one-time source coverage at every level, child ownership, edge incidence, strict triangle reduction and monotonic conservative error.
- Connected bounded clusters are used for merged recursive levels. Base/source ingestion remains Morton-based because connected base partitions can produce skinny/tiny regions that the current boundary-preserving QEM reducer cannot reliably simplify.
- Recursive parent/child group links are derived from source ancestry and reject non-nested or split regions.
- Source-edge adjacency identifies neighboring regions. Projected-error selection uses bounds, camera distance, vertical FOV, viewport height, near plane, transform scale bound, accumulated path error and hysteresis.
- A 2:1 neighbor-level constraint refines overly coarse selected regions. Mixed-level seams are identified from shared source edges.
- The current seam stitcher inserts collinear boundary vertices into coarse-side edges and re-triangulates affected faces. Frontier stitching is transactional: output is published only if all seams succeed.
- A selected and stitched frontier can be merged into one indexed MeshData, validated by cluster/hierarchy builders and submitted through Scene to the GPU culling/indirect path.

## Renderer-owned CPU runtime

The per-entity `BlackMeshLodRuntime` now owns the recursive hierarchy, links, group bounds, per-view state and hysteresis history. The renderer initializes it for a Black-Mesh mesh, updates it with actual world/view/projection matrices and viewport height, and submits the selected geometry.

A selected mesh is uploaded only when the frontier/geometry changes; repeated identical frames avoid duplicate selected-LOD uploads. Renderer tests exercise camera near/far transitions, return to the lossless frontier, transforms, scene rebuilds, GPU culling oracle validation and count-buffer indirect submission on D3D12 and Vulkan.

This is a real renderer lifecycle integration for the current CPU-selected mesh path. It is not yet a production asset pipeline, multi-view policy, GPU-resident LOD selection or arbitrary production attribute path.

## Persistent multi-resolution GPU LOD atlas builder

New implementation files:
- `engine/black_mesh_gpu_lod.h`
- `engine/black_mesh_gpu_lod.cpp`
- `tests/black_mesh_gpu_lod_tests.cpp`

The builder combines lossless base clusters and every simplified parent representation into one immutable cluster atlas. It records:
- a contiguous base-cluster range followed by appended parent clusters;
- one node for each spatial parent group;
- one or more root node IDs;
- finer child references to clusters or lower-level nodes;
- the node's coarse renderable cluster IDs;
- conservative node bounds, local error and cumulative geometric error.

Validation covers cluster geometry, exact group/base-cluster and source-triangle ownership, parent-cluster ownership, bounds containment, parent/child level relationships, error monotonicity, roots/reachability/cycles, numeric overflow and allocation failure. Output publication is transactional, so a failed build leaves the previous valid atlas untouched. Rebuilds are deterministic.

The synthetic grid fixture reports 9 nodes, 1 root, 16 base clusters, 22 parent clusters (38 total) and 8 links in both Debug and Release.

**Implementation update (2026-11-17):** the renderer packs atlas records for GPU use, performs GPU coarse/fine selection/traversal, compacts selected clusters, and feeds the existing D3D12/Vulkan visibility/count-buffer indirect path. The CPU runtime remains the oracle/fallback. Local-space atlas geometry and transform-only bounds updates avoid rebuilding immutable geometry when an entity transform changes. See docs/CURRENT_STATUS.md for current evidence and docs/WORKTREE_CHECKPOINT.md for snapshot rules.

## GPU visibility path used by GPU LOD traversal

The separate formal Spike C renderer path has advanced:
- D3D12/Vulkan hierarchy traversal compacts only visible nodes into per-depth frontiers; rejected parents do not enqueue descendants.
- GPU compute derives indirect dispatch dimensions from the active frontier count.
- Leaf culling compacts visible cluster draw commands; a GPU count buffer drives indexed-indirect submission.
- Capacity checks, CPU visibility oracle comparison, repeated-frame/scene-rebuild tests and presented-pixel checks are present.

Focused 100-node/296-cluster renderer fixture: 58 nodes visited, 27 visible nodes, 5 levels; 17 clusters submitted; one count-buffer indirect draw. These are fixture correctness/work-efficiency numbers, not a paired performance benchmark or a global speedup claim.

## Verification record

- Recursive hierarchy fixture: 256 → 144 → 86 triangles; eight LOD1 groups → one LOD2 root.
- High projected error selects the eight fine groups; low projected error with children-current state selects the coarse root.
- Synthetic three-level balancing forces an LOD3 neighbor to LOD2, yields a balanced frontier, reports a mixed-level seam, and reduces T-junction count from 1 to 0.
- Malformed ownership, non-nested links, invalid seam references and failed operations are rejected transactionally.
- GPU atlas builder Debug/Release: 9 nodes, 1 root, 16 base clusters, 22 parent clusters, 8 links; all dedicated checks pass.
- Full Debug and Release solution builds pass. Each full CTest run reports 40 enabled tests passed, zero failed, and one Intel Vulkan-iGPU test disabled. See docs/CURRENT_STATUS.md for the current logs and exact snapshot.
- D3D12/Vulkan renderer integration tests exercise compacted-frontier culling, count-buffer indirect drawing and camera-driven renderer-owned LOD.

## Limits — do not overclaim

- GPU LOD selection/traversal is integrated in the renderer on D3D12/Vulkan, but adversarial production-scale capacity, lifetime, device-loss and multi-view coverage remains open.
- CPU selection/hysteresis and 2:1 mixed-LOD balancing remain the reference/oracle path; do not imply all transition policy is GPU-resident.
- Seam handling currently covers straight/collinear shared boundaries and the current position+color vertex model. Curved/non-planar boundaries, multi-patch corners, normals, tangents, UVs, material seams, skinning, deformation and GPU-safe morphing remain open.
- Base ingestion still uses Morton clustering. Do not switch to connected base clustering until skinny/tail-cluster quality and simplification are robust.
- No production asset, ≥10M-triangle scalability, streaming, virtualized page residency, visibility-buffer rasterization/material resolve, HZB, VRAM saving or Nanite parity has been demonstrated.
- GPU frontier fixture counters are not a paired speedup measurement. Existing fanout timings are absolute intervals, not a culling speedup.

## Next engineering gates

1. Profile and optimize recursive spatial hierarchy build time. The 7,938-triangle terrain fixture currently takes 24.444 s to build and 46 ms to validate; see docs/NEXT.md.
2. Add adversarial GPU traversal tests for empty/deep/all-coarse/all-fine/mixed-depth frontiers, counter overflow, selected-cluster capacity, synchronization, transforms and multi-view policy.
3. Add shared atlas caching, memory accounting, device-loss recovery and fence-safe retirement.
4. Extend seam and attribute support to curved/non-planar/multi-patch boundaries and production vertex/material data.
5. Build the production import/payload, HZB, visibility/material and streaming systems.
6. Meet the vision's ≥10M-triangle no-manual-LOD demo gate.
7. Compare fairly with Unreal Nanite and claim advantages only when repeatable quality/performance/memory evidence supports them.

## Related records

- [Black-Mesh product vision](BLACK_MESH_VISION.md)
- [Consolidated engineering findings](BLACK_MESH_FINDINGS.md)
- [Spike A cluster builder](black-mesh-spike-a-cluster-builder.md)
- [Spike B hierarchy](black-mesh-spike-b-cluster-hierarchy.md)
- [Spike C culling and CPU reference](black-mesh-spike-c-culling.md)
- [Spike C GPU implementation detail (historical Spike D filename)](black-mesh-spike-d-gpu-driven-culling.md)
- [Current implementation status](../docs/CURRENT_STATUS.md)
- [Active engineering backlog](../docs/BACKEND_OPEN_TASKS.md)
- [Next continuation checkpoint](../docs/NEXT.md)
