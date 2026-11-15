# Black-Mesh Spike B — bottom-up cluster hierarchy

**Date:** 2026-11-15
**Status:** Implemented, adversarially unit-tested, and CPU/memory-measured. This is a tree-shaped DAG over immutable Spike-A leaves. **Renderer follow-on supersession (2026-11-15):** the initial per-leaf ancestor-chain GPU path described in this report was superseded by level-synchronous top-down hierarchy visibility on D3D12/Vulkan; see [GPU Spike D](black-mesh-spike-d-gpu-driven-culling.md) and [the closeout handoff](../docs/HANDOFF-2026-11-15-closeout.md). Shared-child DAG deduplication, simplification, and compacted visible-frontier scheduling remain open.

## Question

Can the lossless Spike-A leaf clusters be organized into a deterministic bottom-up hierarchy with conservative spatial bounds and explicitly separated approximation-error semantics? What are the build-time and metadata costs of fanouts 2, 3, 4, 8, and 16?

## Representation contract

engine/black_mesh_hierarchy.{h,cpp} defines an acyclic, indexed hierarchy. The current topology is a tree (a DAG with one parent per non-root node); every leaf cluster is referenced exactly once. It deliberately does not share a child between multiple parents. Leaf clusters and their vertex/index data remain unchanged and resident.

- **Leaf reference:** typed (cluster, index) pointing to an immutable MeshCluster.
- **Internal reference:** typed (node, index) pointing to an earlier, already-built node. Typed references avoid magic high-bit encodings.
- **Node fanout:** configurable 2–16. Consecutive references in stable leaf order are grouped bottom-up. A final singleton is promoted unchanged instead of creating a useless unary node. Nodes are appended in postorder, so every internal child index is lower than its parent index.
- **Root:** a typed reference. A one-leaf hierarchy uses that leaf directly and creates no unary node.
- **AABB:** exact component-wise union of child AABBs; no inflation is introduced.
- **Sphere center:** midpoint of the parent AABB computed in double and stored as float.
- **Sphere radius:** maximum distance from the stored float center to any AABB corner, computed in double and rounded outward to float (the next representable float is used if round-to-nearest would undershoot). This encloses the complete parent AABB despite center conversion rounding.
- **maxChildSphereReach:** maximum over immediate children of distance(parentCenter, childBoundSphereCenter) + childBoundSphereRadius, computed in double and rounded outward to float. A leaf child sphere is derived afresh from its validated AABB (not trusted from caller-supplied leaf sphere metadata); an internal child uses its already conservative node sphere. It is a spatial child-bound reach metric, not geometric/LOD error.
- **geometricError:** maximum inherited child error. The hierarchy introduces no geometric approximation, so Spike-A leaves (whose error is exactly zero) yield exactly zero at every parent. No nonzero simplification error is claimed.
- **descendantClusterCount:** exact count of leaf clusters below a node.
- **Validation:** fanout, cluster spans, local indices, source-triangle references, finite vertex positions and metrics, ordered AABBs, and vertex containment are checked. Parent calculations use double intermediates; if a conservative sphere/reach cannot be represented as finite float, the build fails transactionally and leaves output empty.

## Verification

black_mesh_hierarchy_tests covers:
- Deterministic topology and child references for fanouts 2, 3, 4, 8, and 16.
- Bottom-up ordering, valid child spans, fanout limits, one-time leaf reachability, and exact descendant counts.
- Parent AABB containment of child AABBs, parent sphere containment of the AABB, and conservative child-bound-sphere reach for leaf and internal children.
- Spike-A builder output flowing into the hierarchy builder.
- Zero geometric error and maximum inherited error propagation.
- Single-leaf root without a unary node; degenerate point geometry; widely disconnected clusters; large finite coordinates; and explicit rejection of unrepresentable parent spheres.
- Invalid fanout, empty leaves, NaN bounds, inverted AABBs, infinite leaf vertices, and out-of-range cluster spans.
- Transactional failure behavior (no partially published hierarchy).

Debug and Release full-project builds succeeded. Full CTest in both configurations: 26 registered, 25 enabled passed, 0 failed; rhi_vulkan_igpu remains disabled due the existing documented Intel Vulkan driver crash.

## Release benchmark method

MSVC 18.11 Release on the Windows reference host. Spike-A builds a mildly displaced 256×256 grid (66,049 vertices, 131,072 triangles) into 2,048 leaves using the existing 64-triangle default. Hierarchy construction is measured separately from leaf building. Three warmup rounds and 15 measured rounds; all five fanouts are run in each round with rotating order and alternating direction. p50 is the median; max is the maximum of 15 observations, not a statistically stable p95. Raw output: docs/benchmarks/2026-11-15-black-mesh-spike-b.txt.

| Fanout | Nodes | Child refs | Build p50 / max | Hierarchy metadata | Extra vs flat leaf metadata | Total payload delta |
|---:|---:|---:|---:|---:|---:|---:|
| 2 | 2,047 | 4,094 | 0.633 / 0.920 ms | 163,772 B | 111.1% | +163,772 B |
| 3 | 1,025 | 3,072 | 0.595 / 0.822 ms | 90,188 B | 61.2% | +90,188 B |
| 4 | 683 | 2,730 | 0.546 / 0.643 ms | 65,564 B | 44.5% | +65,564 B |
| 8 | 293 | 2,340 | 0.521 / 0.930 ms | 37,484 B | 25.4% | +37,484 B |
| 16 | 137 | 2,184 | 0.527 / 0.870 ms | 26,252 B | 17.8% | +26,252 B |

sizeof(HierarchyNode)=64, sizeof(HierarchyChild)=8, and sizeof(MeshCluster)=72 on this 64-bit MSVC build. The flat leaf metadata is 147,456 B; vertex/index/source-ID payload is 4,159,280 B; flat total is 4,306,736 B. The hierarchy is additive: it does not replace leaf descriptors or payload. Thus fanout 16 raises the measured payload from 4,306,736 B to 4,332,988 B (+26,252 B, +0.609%); fanout 8 adds 37,484 B (+0.871%). Allocator capacity, heap overhead, serialization alignment, and any future GPU representation are excluded.

## Verdict

**Spike B passes the representation and conservative-bound question.** The hierarchy is deterministic and lossless, with exact AABBs, outward-rounded AABB spheres, and a separate child-sphere reach measure. No merge-induced geometric error exists because no geometry is merged or simplified.

On this regular-grid workload, fanouts 8 and 16 have similar build p50 (0.521 and 0.527 ms); the 15-sample maxima are noisy and are not p95 estimates. Fanout 16 minimizes hierarchy metadata (17.8% of the flat leaf-descriptor bytes), while fanout 8 is only 11.2 KiB larger and had a slightly lower p50 in this run. Fanout 4 remains the API default pending GPU traversal/culling measurements: this benchmark does not measure node visit count, culling selectivity, branch divergence, or GPU bandwidth, so it cannot establish the best runtime fanout.

The hierarchy adds metadata; it is not a net memory-saving compression of the mesh. The current tree has no shared-child DAG deduplication and does not create parent proxy geometry or LODs. Renderer integration currently uploads the tree for per-leaf GPU ancestor-chain traversal, but no GPU speedup, VRAM reduction, streaming, or 10M-triangle claim is made.

## Next questions

- GPU follow-on: compare per-leaf ancestor-chain traversal with a top-down node-frontier traversal; measure node visits, shared-ancestor duplication, indirect submission, and fanout sensitivity. Depth-pyramid occlusion remains a separate gate.
- Evaluate shared-child DAG construction only if overlapping parent groups produce meaningful reuse without pathological fanout or traversal duplication.
- Define a stable .bsx v2 serialization contract only after GPU consumption and version compatibility are specified.