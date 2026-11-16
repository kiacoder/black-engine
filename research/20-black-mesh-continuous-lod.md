# Black-Mesh Continuous LOD — Research and Engineering Record

**Research date:** 2026-11-16
**Scope:** Recursive spatial parent representations, screen-space LOD selection, neighbor balancing, and mixed-resolution seam handling. This record describes the CPU reference path and its verified connection to the existing GPU cluster-culling renderer. It does not claim a production virtualized-geometry system.

## Objective

A virtualized geometry renderer cannot simply select independent simplified meshes per spatial region: neighboring regions can choose different detail levels and create cracks or T-junctions. Black-Mesh therefore needs a nested hierarchy with source-triangle ancestry, conservative geometric error, a view-dependent selected frontier, neighbor constraints, and a robust transition strategy. The CPU implementation is the correctness oracle for a later GPU-resident traversal.

## Current implementation

- Recursive spatial LOD merges spatial parent groups into globally indexed levels and re-clusters each merged level.
- The generated reference fixture reduces 256 source triangles to 144 at LOD1 and 86 at LOD2. Eight LOD1 groups map to one LOD2 root.
- Original source-triangle ancestry is propagated through simplification. Validation checks exact one-time source coverage at every level, child ownership, edge incidence, strict triangle reduction, and monotonic conservative error.
- Connected bounded clusters are used for merged recursive levels. Base/source ingestion remains on the Morton builder because connected base partitions can produce skinny/tiny regions that the current boundary-preserving QEM reducer cannot reliably simplify.
- Recursive parent/child group links are derived from source ancestry and reject non-nested or split regions.
- Source-edge adjacency identifies neighboring regions. The CPU frontier selector uses per-group camera distance, bounds radius, vertical FOV, viewport height, near plane, transform scale bound, accumulated path error, and hysteresis.
- A 2:1 neighbor-level constraint refines overly coarse selected regions. Mixed-level seams are identified from shared source edges.
- The existing seam stitcher inserts collinear boundary vertices into coarse-side edges and re-triangulates affected faces. Frontier stitching is transactional: output is published only if all seams succeed.
- The selected and stitched frontier can be merged into a single indexed MeshData, validated by cluster/hierarchy builders, and submitted through Scene to the existing D3D12 GPU cluster-culling and indirect-draw path.

## Verification record

- Recursive hierarchy fixture: 256 → 144 → 86 triangles; eight LOD1 groups → one LOD2 root.
- High projected error selects the eight fine groups; low projected error with children-current state selects the coarse root.
- Synthetic three-level balancing forces an LOD3 neighbor to LOD2, yields a balanced frontier, reports a mixed-level seam, and reduces T-junction count from 1 to 0.
- Malformed ownership, non-nested links, invalid seam references, and failed operations are rejected transactionally.
- Focused Debug and Release tests for clusters, recursive spatial LOD, spatial LOD, and D3D12 renderer GPU culling passed 4/4 in both configurations.
- Fresh full Debug and Release CTest runs each registered 37 tests: 36 enabled passed, zero failed, and one Intel Vulkan-iGPU test remained disabled.
- The formal GPU Spike C path is hardware-verified on D3D12 and Vulkan: hierarchy compute visibility, leaf culling, fixed-slot indexed-indirect commands, explicit transitions, native indirect draw, readback validation against the CPU oracle, repeated-frame reuse, transform rebuild, and presented pixels.

## Limits — do not overclaim

- Frontier selection and balancing are CPU reference work. They scan source-triangle coverage/adjacency and are not a scalable per-frame GPU hierarchy traversal.
- The renderer does not yet own the LOD selection state. The exact CPU-selected frontier has been submitted through D3D12 GPU culling; a renderer-owned and Vulkan-validated mixed-LOD frontier remains a gate.
- Seam handling currently covers straight/collinear shared boundaries and the current position/color vertex model. Curved/non-coplanar boundaries, multi-patch corner cases, normals, tangents, UVs, material seams, skinning, deformation, and GPU-safe morphing remain open.
- Base ingestion still uses Morton clustering. Do not switch to connected base clustering until skinny/tail-cluster quality and simplification are robust.
- No production asset, ≥10M-triangle scalability, streaming, virtualized page residency, visibility-buffer rasterization, HZB, VRAM saving, or Nanite parity has been demonstrated.
- Spike C GPU timings are absolute measurements and fanout sensitivity, not a speedup: no direct/no-culling A/B baseline exists.

## Next engineering gates

1. Improve connected base-cluster tail rebalancing and compactness; prove deterministic coverage, bounded sizes, edge connectivity, adversarial topology behavior, and useful QEM reduction before replacing Morton ingestion.
2. Expand mixed-LOD tests to non-planar and curved boundaries, multiple adjacent patches, holes/boundaries, reversed edge orientation, incompatible attributes, and repeated camera refinement/coarsening.
3. Define a renderer-owned per-frame LOD selection contract and validate the same frontier on D3D12 and Vulkan.
4. Move hierarchy traversal and selected-frontier compaction to GPU-resident buffers with bounded capacity, explicit overflow detection, conservative fallback, and CPU-oracle/no-false-negative verification.
5. Extend FrameGraph from texture-only resources to typed buffers and explicit read/write/indirect/transfer hazards, lifetimes, and fence-safe reuse.
6. Add sampled-texture compute bindings before implementing HZB. The current depth convention is forward-Z (near 0, far 1, clear 1, LESS), so a conservative HZB uses maximum-depth reduction.
7. Implement visibility-buffer rasterization/material resolve, virtualized residency and streaming, then measure end-to-end performance and actual VRAM on representative real assets.
8. Meet the vision's ≥10M-triangle no-manual-LOD demo gate before claiming Nanite-equivalent capability.

## Related records

- [Black-Mesh product vision](BLACK_MESH_VISION.md)
- [Consolidated engineering findings](BLACK_MESH_FINDINGS.md)
- [Spike A cluster builder](black-mesh-spike-a-cluster-builder.md)
- [Spike B hierarchy](black-mesh-spike-b-cluster-hierarchy.md)
- [Spike C CPU reference and culling audit](black-mesh-spike-c-culling.md)
- [Spike C GPU implementation detail (historical Spike D filename)](black-mesh-spike-d-gpu-driven-culling.md)
- [Current implementation status](../docs/CURRENT_STATUS.md)
- [Active engineering backlog](../docs/BACKEND_OPEN_TASKS.md)
- [Next continuation checkpoint](../docs/NEXT.md)
