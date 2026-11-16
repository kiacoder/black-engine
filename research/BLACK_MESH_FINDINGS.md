# Black-Mesh — consolidated engineering findings

**Reconciled:** 2026-11-16
**Role:** synthesis of current Black-Mesh research and repository evidence. This is a findings record, not a second live status page. For present implementation/test truth see docs/CURRENT_STATUS.md; for the next tasks see docs/BACKEND_OPEN_TASKS.md.

## 1. Product-level conclusion

Black-Mesh is the intended Nanite-equivalent virtualized-geometry system for Black Engine. It is not synonymous with cluster construction, a GPU culling demo, or the current renderer path. The complete product must connect asset ingestion, clustering, hierarchy/LOD, view-dependent traversal, robust mixed-resolution transitions, visibility/rasterization, material resolution, occlusion, streaming/residency, diagnostics, and measured production-scale behavior.

**Current verdict:** the project has a credible cluster/hierarchy foundation, a hardware-verified D3D12/Vulkan level-synchronous GPU visibility/indirect path, and a growing CPU continuous/spatial LOD reference pipeline. It does not yet have a complete renderer-owned virtual-geometry system. There is no Nanite-parity, speedup, VRAM-saving, or 10M-triangle production claim.

## 2. Representation layers must not be conflated

### Spike A — source cluster representation

The base cluster builder creates deterministic, lossless clusters:
- Source geometry is partitioned in stable source/Morton-oriented order.
- A cluster uses local 16-bit indices; the current cluster-size contract caps the triangle count at 126.
- Bounds are conservative.
- The representation is lossless, so the base cluster's geometric approximation error is zero.
- The ordinary base-ingestion path remains Morton-based.

A separate deterministic edge-connected cluster builder is present and is used to repartition recursively merged LOD meshes. It is not yet proven robust/compact enough to replace base Morton ingestion for arbitrary production assets. Tail clusters and skinny/disconnected components remain an explicit research problem.

### Spike B — lossless reference hierarchy

Spike B builds a deterministic bottom-up, tree-shaped hierarchy over immutable Spike-A leaves. Parent nodes store references and conservative spatial bounds; this is not a proxy-geometry LOD hierarchy and not a shared-child-deduplicated DAG.

Semantic distinction:
- **geometricError** is the maximum inherited child approximation error. It remains zero for lossless leaf geometry and the current lossless hierarchy.
- **maxChildSphereReach** describes spatial reach of child spheres. It is not geometric approximation error.
- Parent AABBs are exact unions of their child AABBs; sphere bounds are rounded outward to remain conservative.

The 2026-11-16 audit hardened failed-build publication so an unsuccessful build cannot destroy previously published valid output. Its Release benchmark uses three run blocks, three warmups plus fifteen measured rounds per block, all five fanouts in each round: 45 measured observations per fanout. It records both logical metadata size and vector-capacity/reserved size. No strong CPU optimum was observed; fanout 4 remains a conservative default, not a proven winner.

### CPU LOD hierarchy — a separate representation

The CPU LOD work creates simplified parent geometry and spatial regions. It is not the Spike-B lossless hierarchy. It has its own topology, error, ancestry, neighbor, and transition semantics. Do not overload Spike-B's inherited lossless error with simplification error.

## 3. Simplification and error: two separate answers

### QEM simplification

The current CPU simplifier is a deterministic endpoint-collapse quadric-error-metric (QEM) prototype with topology/flip/boundary protections. It operates on the current MeshData position/color representation and is intentionally bounded for research fixtures. The QEM cost ranks collapse candidates; **it is not a conservative geometric-error bound**.

Limitations include the supported attribute set, bounded input/work budgets, and absence of a production import/deformation/material pipeline. This is not yet a general replacement for a production offline mesh optimizer.

### Conservative geometric error

A separate evaluator estimates a conservative symmetric mesh-to-mesh Hausdorff upper bound. Its method uses subdivided triangle samples and a one-Lipschitz cover-radius term to account for unsampled points. It has bounded work (including a finite pair-test budget) and bounded subdivision depth. The result is a mesh-space error estimate with a conservative construction, not a QEM objective and not a pixel-error guarantee by itself.

Projected error requires additional inputs and policy: camera projection, viewport, distance/depth, object transform and scale, near-plane behavior, and hysteresis. World-space/mesh-space units must not be mixed. Non-uniform scaling and per-view selection need explicit contracts.

## 4. Parent representations and recursive spatial LOD

The CPU work established several separate steps:

1. Build a simplified parent representation from child geometry.
2. Preserve original source-triangle ancestry as collapses and parent levels are generated.
3. Form connected spatial parent groups from source topology.
4. Weld/merge parent regions into global coarser levels.
5. Re-cluster recursively merged levels with bounded edge-connected clusters.
6. Accumulate conservative mesh-space error across successive levels.
7. Link fine regions to their next-level parent regions using source ancestry.

Synthetic evidence:
- Whole-mesh chain: 128 → 64 → 32 triangles, cumulative conservative error 1.00018 mesh-space units.
- Recursive spatial fixture: 256 → 144 → 86 triangles; 8 level-1 groups → one root group; cumulative conservative error 2.90139 source-mesh units. Original source-triangle ancestry is retained.

These fixtures prove bounded algorithmic properties for the tested inputs, not arbitrary asset scalability or image quality. Production meshes with disconnected components, non-manifold topology, sliver triangles, thin structures, and pathological boundaries still require adversarial testing.

## 5. Mixed-resolution topology and CPU frontier

The CPU reference path includes:
- triangle-neighbor discovery from shared source edges;
- cross-level parent/child region links derived from original-triangle ancestry;
- transactional rejection when regions split or violate nesting assumptions;
- view-dependent selection based on projected error and hysteresis;
- a 2:1 neighboring-level balance constraint;
- T-junction detection and insertion of missing collinear boundary vertices;
- coarse-side boundary retriangulation and a symmetric/transactional seam operation;
- a merged selected-frontier MeshData result that can pass the existing cluster and hierarchy builders.

The stitcher currently addresses straight/collinear shared boundaries. It is not a general curved/non-planar seam system and does not yet solve multi-patch corners or arbitrary attribute seams. Selection is a CPU reference/vertical slice, not a renderer-owned runtime subsystem. The selected CPU frontier has been exercised through the D3D12 GPU culling/indirect path; do not claim equivalent Vulkan frontier integration without a test.

## 6. Formal Spike C — GPU hierarchy visibility and indirect draw

The formal GPU-culling milestone is **Spike C**. A detailed implementation report was initially named with the working label “Spike D”; its filename is retained for historical provenance, not as a separate milestone.

Current D3D12 and Vulkan path:
1. Pack the hierarchy root-to-leaf.
2. Dispatch one visibility kernel for each hierarchy depth (level-synchronous top-down propagation).
3. Run a leaf-culling stage that consumes parent visibility and writes one fixed indexed-indirect command slot per cluster.
4. Zero index/instance counts for rejected clusters.
5. Submit one fixed-count indexed-indirect draw.

Correctness requirements/evidence:
- CPU flat and hierarchy oracles agree exactly.
- GPU readback uses a one-sided no-false-negative condition; conservative extra visible clusters are acceptable.
- Integration covers a 31-cluster correctness fixture (20 visible, 11 rejected), a 2,048-cluster/131,072-triangle workload fixture, repeated frames, scene-transform rebuilds, and presented pixels.
- D3D12 and Vulkan GPU-culling tests pass on the RTX 4060 in Debug and Release.
- Separate RHI tests exercise GPU-generated indirect dispatch: a canonical compute shader writes {3,1,7} dimensions into a DeviceLocal argument buffer; a second indirect dispatch consumes those dimensions and readback verifies output.

**Scheduling limitation:** this is level-synchronous traversal, not compacted-frontier traversal. Every node in a level is dispatched, including descendants of rejected parents. The implementation has no visible-node/leaf compaction, no count-buffer indirect draw, no HZB occlusion, and no general Frame Graph compute/buffer-resource path.

## 7. Benchmark findings — do not overstate

### GPU fanout sensitivity

RTX 4060 Laptop GPU, Release capture. These are absolute p50 intervals, not speedup ratios.

| Fanout | D3D12 compute p50 | D3D12 GPU-frame p50 | Vulkan compute p50 | Vulkan GPU-frame p50 |
|---:|---:|---:|---:|---:|
| 2 | 32.768 µs | 76.800 µs | 35.968 µs | 89.664 µs |
| 4 | 20.480 µs | 65.536 µs | 22.880 µs | 76.512 µs |
| 8 | 15.360 µs | 59.392 µs | 18.368 µs | 75.872 µs |
| 16 | 12.288 µs | 57.344 µs | 15.808 µs | 69.888 µs |

Across fanout 2→16, the measured compute interval falls 62.5% on D3D12 and 56.1% on Vulkan; the measured GPU-frame interval falls 25.3% and 22.1%. This shows fanout sensitivity within this workload. It does not show a culling speedup because there is no matched no-culling/direct-draw control. It does not establish a global optimal fanout.

The workload contains 131,072 triangles / 2,048 clusters, of which 240 are visible and 1,808 rejected. Treat it as a correctness/performance-workload fixture, not proof of 10M-triangle scalability.

### CPU Spike-B hierarchy build

45 measured observations per fanout:
- CPU build p50: approximately 0.5318 ms at fanout 4, 0.5152 ms at fanout 8, and 0.5207 ms at fanout 16.
- Logical hierarchy metadata: 65,616 / 37,536 / 26,304 bytes for fanout 4 / 8 / 16.
- No decisive CPU latency winner; fanout 4 is retained conservatively.
- Logical bytes and vector capacity are different memory measures and both are reported.

### Frame Graph cost

The paired 20k shared-static Release experiment measured GPU p50 about 7.5% higher in graph mode on D3D12 and 3.1% higher on Vulkan. CPU p50 differences were small and within run-to-run noise. The three-slot transient target pool reserved 11,796,480 bytes. The renderer currently has one transient color resource in the graph. Physical aliasing is functionally tested separately, but no production-path VRAM reduction or graph performance win is established.

Raw captures and detailed methods are in docs/benchmarks/README.md. Never edit raw rows to make them match a narrative.

## 8. Cross-engine research synthesis

The official-source competitor study covers:
- Unreal: Nanite adaptive hierarchy traversal, Render Dependency Graph, World Partition/HLOD, async PSO precaching and task scheduling.
- Unity: ECS archetype chunks, Burst/Jobs safety and scheduling, GPU Resident Drawer, GPU occlusion, Render Graph resource lifetimes.
- Godot: renderer tiers, server-level escape hatches, MultiMesh, threading and resource caching.
- 2026 research extension: visibility buffers, primitive-size classification and software-raster scheduling.

The transferable lesson is not “copy the competitor.” Use data-oriented ownership, explicit graph/resource lifetime, measured culling profitability, background compilation/streaming, and clear escape hatches as hypotheses. Adopt a technique only through a Black Engine contract, first-party implementation, correctness oracle, paired measurement and resource accounting. Full citation/source list remains in research/19-competitor-cheat-codes-unity-godot-unreal.md.

## 9. RHI and Frame Graph boundary

RHI v2.2 exposes D3D12/Vulkan compute/storage buffers, direct and GPU-generated indirect dispatch, buffer transitions/copies/readback, and fixed-count indexed-indirect draw. The indirect-dispatch follow-up requires a fresh pipeline binding snapshot and all declared storage bindings; Vulkan uses fence-recycled immutable descriptor-set snapshots.

Frame Graph v0.3 remains texture-only. It does not yet declare buffers, derive buffer hazards, schedule compute passes, or allocate/alias buffer resources. Having a low-level RHI operation does not mean the graph understands it.

Vulkan shader ingestion currently supports registered canonical GLSL sources matched to build-time SPIR-V modules. General arbitrary runtime shader ingestion is open.

## 10. Current engineering conclusion and next gates

The strongest next step is not another isolated culling kernel. It is to make continuous LOD an engine-owned runtime capability: define state ownership and invalidation; connect actual camera, projection, transform, viewport and loaded mesh data; select/balance/stitch per view; submit the result through both modern renderer paths; and measure the complete path. Then harden transitions and base clustering against real topology. GPU visible-frontier compaction follows with the current level-synchronous path retained as the correctness/performance baseline.

See docs/BACKEND_OPEN_TASKS.md for the ordered backlog and docs/NEXT.md for the exact next continuation point.
