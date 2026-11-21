# Black-Mesh Spike B — bottom-up cluster hierarchy

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

**Implementation:** 2026-11-15
**Audit and benchmark refresh:** 2026-11-16
**Status:** Implemented, adversarially tested, and CPU/memory-measured. The audit hardened failed-build publication and expanded benchmark evidence from 15 to 45 measured observations per fanout. This is a tree-shaped DAG over immutable Spike-A leaves, not a shared-child DAG.

## Question

Can the lossless Spike-A leaf clusters be organized into a deterministic bottom-up hierarchy with conservative spatial bounds and precisely separated approximation-error semantics? What are the build-time and metadata costs of fanouts 2, 3, 4, 8, and 16?

## Representation contract

The engine/black_mesh_hierarchy header and implementation define an acyclic indexed hierarchy. Its current topology is a tree: every non-root node has one parent and every leaf cluster is referenced exactly once. No child is shared between multiple parents. Leaf clusters and their vertex/index/source-triangle arrays remain immutable and resident; hierarchy construction adds references and bounds only.

- **Leaf reference:** a typed (cluster, index) reference to an immutable MeshCluster.
- **Internal reference:** a typed (node, index) reference to an earlier, already-built node. The explicit kind avoids magic high-bit encodings.
- **Node fanout:** configurable from 2 through 16. Consecutive references in stable leaf order are grouped bottom-up. A final singleton is promoted unchanged instead of creating a unary node. Nodes are appended bottom-up, so every internal child index is lower than its parent index.
- **Root:** a typed reference. A one-leaf hierarchy uses that leaf directly and creates no unary node.
- **AABB:** the component-wise union of child AABBs. It is exact as a bound union; it is not a claim that the AABB contains no empty space.
- **Sphere center:** the midpoint of the parent AABB, evaluated in double precision and stored as float.
- **Sphere radius:** the maximum distance from the stored float center to any of the eight AABB corners. Distances are evaluated in double; conversion to float is rounded outward. This encloses the full parent AABB despite center-conversion rounding.
- **maxChildSphereReach:** max(distance(parentSphereCenter, childBoundSphereCenter) + childBoundSphereRadius) over immediate children. The calculation uses double intermediates and outward float rounding. A leaf child's sphere is derived from its validated AABB rather than trusting caller-supplied leaf sphere metadata; an internal child uses its already-conservative node sphere. This is a spatial reach measure, **not** geometric deviation, edge length, or LOD error.
- **geometricError:** a nonnegative conservative approximation-error upper bound in mesh-space units, inherited from the represented child payloads. A hierarchy node has no proxy mesh: it only groups references. Its value is the maximum child/descendant error, and grouping contributes exactly zero new error. Spike-A leaves are lossless and declare exactly zero, so every Spike-B node remains exactly zero. No simplification or merge-induced geometric error is claimed.
- **maxEdgeLength:** remains a leaf scale metric from Spike A. It is not simplification error and is not substituted for geometricError.
- **descendantClusterCount:** exact number of leaf clusters below a node.
- **Validation:** fanout, non-empty leaves, cluster vertex/index/source-triangle spans, local-index range, source-triangle ID range, finite positions and metrics, nonnegative metrics, ordered AABBs, and vertex containment are checked. Parent midpoint, radius, and reach calculations use double intermediates. If a conservative result cannot be represented as finite float, construction fails.
- **Publication semantics:** the builder constructs a private result and assigns it to the caller only after complete success. Invalid input, invalid fanout, or numeric overflow preserves a previously published output unchanged; no partial hierarchy is exposed.

The phrase *tree-shaped DAG* is deliberate: a tree is acyclic, but this implementation does not perform shared-child DAG deduplication. The distinction matters for later memory accounting and traversal work.

## Verification

The black_mesh_hierarchy_tests suite covers:

- Deterministic topology and child references for fanouts 2, 3, 4, 8, and 16.
- Bottom-up child-before-parent ordering, child spans, fanout limits, one-time leaf reachability, and exact descendant counts.
- Parent AABB containment, outward-rounded sphere containment of all AABB corners, and conservative immediate-child sphere reach for both leaf and internal children.
- Actual Spike-A builder output flowing into the hierarchy builder.
- Zero error for lossless leaves and maximum inherited-error propagation for nonzero child bounds.
- Single-leaf root without a unary node; degenerate point geometry; widely disconnected clusters; large finite coordinate ranges; and rejection of an unrepresentable conservative parent sphere.
- Invalid fanout, empty leaves, NaN/inverted bounds, infinite leaf vertices, invalid cluster spans, out-of-range cluster-local indices, out-of-range source-triangle provenance, and negative error/radius metrics.
- Failed rebuilds preserving a previously valid output, including both invalid-fanout and malformed-input failures.

**Current verification on 2026-11-16:** the Spike-B hierarchy test and the full focused Black-Mesh suite (8 tests, including the separately added recursive whole-mesh LOD-chain test) passed in both Debug and Release after CMake reconfiguration. The current graph has 34 registered tests, 33 enabled; rhi_vulkan_igpu remains disabled for the documented Intel Vulkan driver crash. Current full Debug and Release builds are blocked by unrelated uncommitted RHI changes: D3D12/Vulkan GPU-timestamp arrays are mutated from const-qualified contexts, and the Debug Vulkan build also reports array-indexing/any_of errors. Full CTest was not run against the current graph because those full builds did not complete. A prior pre-reconfigure graph passed 32/32 enabled tests in both configurations, including the then-registered D3D12/Vulkan GPU-culling tests; that result is historical, not a current full-project pass. The Spike-B CPU test itself passes in both configurations.

## Release benchmark method

- Host: Windows reference workstation; MSVC 18.11 Release build.
- Input: deterministic mildly displaced 256×256 grid, 66,049 source vertices and 131,072 source triangles. Spike A creates 2,048 immutable leaves using its 64-triangle default.
- Scope: hierarchy construction only. The Spike-A leaf build and renderer/GPU work are outside the timed interval.
- Run structure: three run blocks. Each block has three warmup rounds followed by 15 measured rounds. Every round executes all five fanouts once. Start position rotates and direction alternates across rounds and run-block boundaries.
- Pairing: the median paired ratio is calculated from same-run/same-round elapsed-time ratios against fanout 4, the API default. This reduces fixed-order bias; it does not turn the five fanouts into separate-machine or separate-session experiments.
- Samples: 45 measured observations per fanout. **p50 is the median of those 45 observations; max is the largest of the 45.** Max is not p95 and is sensitive to scheduler/OS interruptions.
- Raw output, including all 270 warmup and measured observations plus summaries: [docs/benchmarks/2026-11-16-black-mesh-spike-b-audit.txt](../docs/benchmarks/2026-11-16-black-mesh-spike-b-audit.txt).

### Release results

| Fanout | Nodes | Child refs | Build p50 / max (ms) | Paired p50 ratio vs fanout 4 | Hierarchy metadata logical | Logical total overhead | Hierarchy metadata reserved | Reserved total overhead |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 2 | 2,047 | 4,094 | 0.6084 / 2.1220 | 1.1340× | 163,824 B | +3.804% | 196,696 B | +3.995% |
| 3 | 1,025 | 3,072 | 0.5630 / 1.9537 | 1.0637× | 90,240 B | +2.095% | 97,064 B | +1.972% |
| 4 | 683 | 2,730 | 0.5318 / 0.9291 | 1.0000× | 65,616 B | +1.524% | 74,344 B | +1.510% |
| 8 | 293 | 2,340 | 0.5152 / 1.2453 | 0.9708× | 37,536 B | +0.872% | 39,472 B | +0.802% |
| 16 | 137 | 2,184 | 0.5207 / 1.8855 | 0.9576× | 26,304 B | +0.611% | 28,272 B | +0.574% |

On this 64-bit MSVC build, sizeof(HierarchyNode)=64, sizeof(HierarchyChild)=8, sizeof(MeshCluster)=72, sizeof(ClusteredMesh)=96, and sizeof(ClusterHierarchy)=64.

The flat representation has:
- 4,159,280 B of logical vertex/index/source-triangle data;
- 147,456 B of logical leaf-cluster descriptors;
- 147,552 B of flat metadata after including sizeof(ClusteredMesh);
- **4,306,832 B logical total**;
- **4,923,178 B capacity-reserved total**.

Hierarchy metadata includes the complete sizeof(ClusterHierarchy) object (both vector headers, typed root, fanout, and ABI padding) plus node/child arrays. Logical totals use vector sizes; reserved totals use vector capacities. For example, fanout 16 raises the logical total to **4,333,136 B** (+26,304 B, +0.611%) and the capacity-reserved total to **4,951,450 B** (+28,272 B, +0.574%). Fanout 8 adds 37,536 B logical and 39,472 B reserved. The hierarchy is additive: it does not replace leaf descriptors or payload.

These byte counts include C++ object headers and vector capacities, but exclude allocator bookkeeping, heap fragmentation, serialization padding, GPU upload alignment, and GPU residency. They are in-memory host-layout measurements, not a portable serialized-format estimate.

## Verdict

**Spike B passes the deterministic representation and conservative-bound question.** The tree preserves immutable Spike-A leaves, gives every leaf exactly one path to the root, and computes conservative parent AABBs/spheres. maxChildSphereReach remains separate from geometricError; no merge-induced geometric error exists because no geometry is merged or simplified.

Fanouts 8 and 16 have close p50 results on this one regular-grid workload (0.5152 ms vs 0.5207 ms); their paired ratios are also close to fanout 4. The observed maxima vary substantially and are not percentile estimates. Fanout 16 minimizes hierarchy metadata, while fanout 8 adds 11,232 B more logical metadata. These measurements do **not** prove that either fanout improves runtime traversal or GPU culling: node visits, culling selectivity, branch divergence, cache behavior under representative scenes, and GPU bandwidth are not measured. Keep API default fanout 4 until a traversal benchmark supports a change.

The hierarchy adds metadata; it is not mesh compression or a net memory-saving representation. It is not a shared-child DAG, creates no proxy geometry, and introduces no LOD. No GPU speedup, VRAM reduction, streaming, production asset serialization, or 10M-triangle result is claimed.

## Remaining work

- Evaluate shared-child DAG deduplication only with a topology-aware workload that can measure reuse against added traversal complexity.
- Benchmark hierarchy traversal/culling using representative spatial distributions and exact CPU/GPU visibility-set oracles before changing the default fanout.
- Integrate the separate CPU parent-representation/LOD work into a recursive, crack-aware hierarchy only after source ownership, boundary compatibility, and conservative accumulated-error contracts are proven.
- Define a stable .bsx hierarchy serialization contract only after the runtime/GPU consumer ABI and version compatibility are specified.
- Keep visibility-buffer rasterization, HZB occlusion, visible-frontier compaction, streaming, and end-to-end performance proof as separate milestones.
