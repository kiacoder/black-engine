# Black-Mesh — consolidated engineering findings

## 30 December 2026 - terrain and foliage parity investigation (GitHub #8)

Controlled source-built Windows validation on D3D12 and Vulkan, on main-based worktrees through 18a54be, isolated shadow receiver comparisons for the native tests. Three opt-in modes in `renderer_gpu_lod_atlas_tests` now retain exact frame evidence.

- `--native-terrain-parity`: 1,536 sloping terrain triangles and 162 opaque geometric foliage triangles; native ordinary versus full-source lossless PBR cluster raster (27 clusters, 1,685 packed vertices). All three cameras were exact in HDR, device depth and coverage within both APIs; ordinary A/B/A restoration exact. Foliage removal changed 2,501 HDR and depth pixels and 126 coverage pixels in each API. Cross-backend masks of linear RGB differences above .001 were identical for ordinary and clustered paths (0/14/8 pixels, symmetric difference zero), with zero coverage mismatch. This is native opaque lossless full-source raster, not native streamed GPU-selected PBR.
- `--native-alpha-terrain-parity`: native ordinary textured alpha-cutout foliage, not clustered mask. Mask/opaque/restore/bare positive controls verified 3,414/2,200/2,226 depth-proven transparent holes and 3,029/2,517/2,679 retained foreground pixels per backend, with zero invalid depth ordering and exact bare HDR at the holes. Masked cross-backend RGB differences above .001 were 0/12/3 pixels, coverage mismatch zero. Alpha cutout was not silently replaced by opaque geometry.
- `--legacy-terrain-atlas-parity`: independent CPU preflight found a deterministic nonplanar gentle parabolic source (256 triangles); all-base near exact XYZ/RGB winding multiset and complete source ancestry, 246 mixed and 178 far triangles. Both APIs matched the actual GPU-selected set/CPU oracle; near full-geometry versus atlas HDR/depth/coverage bit-exact (12,583 covered pixels), ordinary repeat exact. Mixed/far simplification changed 58/88 HDR pixels with zero device-depth or coverage changes. All six ordinary/atlas cross-backend frame comparisons were bit-exact in HDR and depth. Foliage remains ordinary unlit vertex-color geometry in this legacy mode. Existing default actual GPU atlas tests also passed both APIs (256 near / 48 far, CPU mirror, transforms, failure recovery, capacity stress). No native-streamed or alpha-clustered PBR claim follows.
- An earlier fixture preflight rejected a terrain containing legitimate zero-error identity parents. The corrected search prefers a literal all-base frontier, or permits a lossless identity frontier only with exact source triangle attribute/winding multiset and ancestry coverage; the actual qualifying run selected literal all-base. Counts alone never qualify lossless rendering.

Reproduction: build target `renderer_gpu_lod_atlas_tests` in the native Windows build. Run `--legacy-terrain-preflight-only` before GPU runs; set `BLACK_ENGINE_BACKEND=d3d12` or `vulkan` and select the intended available adapter. Run the above opt-in modes separately; optional `BLACK_ENGINE_TERRAIN_PARITY_DUMP` points to an isolated local directory for canonical raw RGBA16F/depth F32 dumps. Physical GPU tests are distinct from hosted CPU/software qualification. Existing partial renderer shadow experiments were not exercised in these scoped tests (native shadow receiver explicitly bypassed, legacy unlit); no shadow fix or performance claim follows.

[Issue #8](https://github.com/kiacoder/black-engine/issues/8): historical v47 five-camera replay now passed on a local integrated shadow-receiver candidate, with shadows enabled. All ten within-API ordinary/clustered images were exact, all ten cross-API comparisons met original thresholds and five difference-mask symmetric differences were zero. Worst MAE .067279, worst affected pixels .847174%; grazing .059658/ .754774%. The local candidate is not published and the final-source replay remains pending. [Complete scope and metrics](../docs/GPU_QUALIFICATION_HANDOFF_2026-12-30.md). Preserve original thresholds and do not attribute a discrepancy to Black-Mesh without causal evidence.

## Current reconciliation — 2026-11-29

Scoped static acceptance is complete, including shared-static 10,485,760 effective triangles, not unique triangles. Native Horizon S38 lossless clustered PBR adapter is full-source, not GPU-selected streamed LOD. v0.23 ordinary mesh shadow envelope reduces submissions without tested LDR changes; not Black Mesh LOD or a timing claim. [S38 evidence](../docs/BLACK_ENGINE_PR005S38_NATIVE_CLUSTER_RASTER.md) · [Project Horizon research](22-project-horizon-empirical-findings.md).

---

## Historical material (retained; not current status)

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

> **Implementation update (2026-11-17):** The former CPU-only GPU LOD atlas builder is integrated into the renderer as a GPU coarse/fine LOD traversal path feeding the D3D12/Vulkan compacted visibility and count-buffer indirect pipeline. The atlas uses local-space geometry, transform-only bounds updates, multi-view refinement and same-mesh immutable GPU/CPU sharing. The 7,938-triangle terrain fixture has since been optimized substantially; see [CURRENT_STATUS](../docs/CURRENT_STATUS.md), [AI_HANDOFF](../docs/AI_HANDOFF.md), [WORKTREE_CHECKPOINT](../docs/WORKTREE_CHECKPOINT.md), and [KNOWN_FAILURES](../docs/KNOWN_FAILURES.md) for current truth.

**Reconciled:** 2026-11-17
**Role:** synthesis of current Black-Mesh research and repository evidence. For current implementation/test truth see [docs/CURRENT_STATUS.md](../docs/CURRENT_STATUS.md); for next tasks see [docs/BACKEND_OPEN_TASKS.md](../docs/BACKEND_OPEN_TASKS.md) and [docs/NEXT.md](../docs/NEXT.md).

## 1. Product-level conclusion

Black-Mesh is the intended comprehensive virtualized-geometry system for Black Engine. Nanite informed the research goals, but no controlled comparison demonstrates equivalence. It is not synonymous with cluster construction, GPU culling or the current LOD renderer vertical slice. Completion requires one integrated pipeline: asset ingestion, clusters, multi-resolution hierarchy, GPU LOD traversal, visible-frontier culling, visibility/rasterization, material resolve, occlusion, streaming/residency, diagnostics and measured production-scale behavior.

**Current verdict (2026-11-17):** lossless/connected clustering, hierarchy construction, D3D12/Vulkan compacted GPU visibility/count-buffer indirect submission, CPU reference LOD, persistent multi-resolution GPU atlases and GPU LOD selection/traversal are integrated. Local-space geometry, transform-only compact bounds updates, multi-view refinement, same-mesh sharing, robust mixed-LOD seam cases and normal/tangent/UV0/material sidecars are implemented and tested. Production HZB, asset streaming/residency, visibility/material resolve and 10M+ acceptance remain open. There is no Nanite parity, speedup, VRAM-saving or superiority claim.

## 2. Representation layers must not be conflated

### Spike A — source cluster representation

- Deterministic source/Morton-oriented lossless cluster partitioning.
- Local 16-bit indices; current cluster cap is 126 triangles.
- Conservative bounds and zero geometric approximation error for the base representation.
- A separate deterministic edge-connected builder is used for recursively merged LOD levels. It is not yet proven robust/compact enough to replace base Morton ingestion for arbitrary assets.

### Spike B — lossless reference hierarchy

Spike B builds a deterministic bottom-up tree over immutable Spike-A leaves. Parent nodes hold references and conservative spatial bounds; this is not the simplified proxy LOD hierarchy and not a shared-child-deduplicated DAG.

- `geometricError` is inherited approximation error and remains zero for lossless source leaves.
- `maxChildSphereReach` describes spatial reach, not simplification error.
- Parent AABBs are exact unions; sphere bounds are rounded outward.
- Failed-build publication is transactional. The Release benchmark recorded 45 observations per fanout and logical/reserved-memory accounting. Fanout 4 remains a conservative default, not a measured global winner.

### CPU LOD hierarchy — separate representation

CPU LOD creates simplified parent geometry and spatial regions. It has separate topology, error, ancestry, neighbor and transition semantics. Do not overload Spike-B's lossless inherited error with simplification error.

## 3. Simplification and geometric error

### QEM simplification

The current deterministic endpoint-collapse QEM prototype has topology/flip/boundary protections and operates on the current position+color mesh representation. QEM cost ranks collapse candidates; **it is not a conservative geometric-error bound**. The implementation is bounded research code, not a production offline mesh optimizer.

### Conservative geometric error

A separate evaluator estimates a conservative symmetric mesh-to-mesh Hausdorff upper bound using subdivided triangle samples and a one-Lipschitz cover-radius term. It has bounded work and subdivision depth. The result is a mesh-space error estimate, not a pixel-error guarantee by itself.

Projected error additionally depends on camera projection, viewport, distance/depth, object transform/scale, near-plane behavior and hysteresis. Non-uniform scaling and multi-view policy must remain explicit.

## 4. Parent representations and recursive spatial LOD

The CPU pipeline:
1. Builds simplified parent representations from child geometry.
2. Preserves original source-triangle ancestry through simplification and parent levels.
3. Forms connected spatial parent groups from source topology.
4. Merges parent regions into globally indexed coarser levels.
5. Re-clusters recursively merged levels with bounded edge-connected clusters.
6. Accumulates conservative mesh-space error across levels.
7. Links fine regions to their next-level parents using source ancestry.

Synthetic evidence:
- Whole-mesh chain: 128 → 64 → 32 triangles; cumulative conservative error 1.00018 mesh-space units.
- Recursive spatial fixture: 256 → 144 → 86 triangles; 8 level-1 groups → one root; cumulative conservative error 2.90139 source-mesh units.

These fixtures prove bounded properties for tested inputs, not arbitrary asset scalability. Disconnected components, non-manifold topology, slivers, thin structures and pathological boundaries need more adversarial/production testing.

## 5. Mixed-resolution topology and renderer-owned CPU runtime

The CPU reference path includes triangle-neighbor discovery, cross-level links from source ancestry, transactional rejection of non-nested regions, projected-error selection with hysteresis, 2:1 neighbor balancing, T-junction detection, insertion of missing collinear boundary vertices and coarse-side retriangulation.

The per-entity `BlackMeshLodRuntime` is now owned by the renderer. It builds hierarchy/state once, updates with actual world/view/projection matrices and viewport height, and preserves hysteresis. The selected geometry is uploaded only when the selected frontier changes. D3D12/Vulkan renderer tests exercise near/far camera changes, return to lossless detail, GPU culling oracle checks and count-buffer indirect submission.

This closes the previous "no renderer-owned runtime LOD" gap for the CPU-selected mesh path. GPU multi-resolution traversal is also integrated (see section 6). CPU selection remains the reference/oracle path for transition policy. Seam handling now covers curved/non-planar, reversed-winding, near-coincident, multi-patch and simple hole-loop cases, with compatible normal/tangent/UV0/material sidecars.

## 6. Persistent multi-resolution GPU LOD atlas and renderer integration

The new `black_mesh_gpu_lod` library combines base lossless clusters and simplified parent clusters into one immutable cluster atlas. It records one node per spatial parent group, root IDs, finer child references, coarse representation cluster IDs, conservative bounds, local error and cumulative error.

Validation checks cluster geometry, exact base-cluster and source-triangle ownership, parent-cluster ownership, bounds containment, level/link consistency, error monotonicity, roots/reachability/cycles, numeric overflow and allocation failure. Build publication is transactional; failed rebuilds preserve the previous valid result. Deterministic rebuild is tested.

Debug/Release synthetic fixture: 9 nodes, 1 root, 16 base clusters, 22 parent clusters (38 total), 8 group links.

**Implementation update (2026-11-17):** the atlas is packed into GPU records and integrated with GPU coarse/fine selection/traversal in the renderer. Selected clusters feed the D3D12/Vulkan compacted visibility and count-buffer indirect draw path. Root remapping, frontier capacity, coarse/base semantics, local-space geometry, transform-only bounds, multi-view selection, capacity/failure hardening, same-mesh sharing and opt-in oracle/readback have focused coverage. Remaining work is production-scale memory/residency, HZB, asset streaming, material resolve and larger acceptance workloads.

## 7. Formal Spike C — GPU compacted-frontier visibility and indirect draw

The GPU LOD traversal feeds this same compacted-frontier visibility/count-buffer indirect path. The visibility implementation remains a separate layer: LOD traversal chooses the representation; visibility traversal rejects out-of-view hierarchy nodes and compacts draw commands; production HZB occlusion remains open.

The GPU culling implementation has progressed beyond the older level-synchronous all-nodes dispatch:

1. Pack the lossless hierarchy breadth-first and maintain a per-depth frontier buffer.
2. Each dispatch consumes only the compacted visible nodes from the previous depth; rejected parents do not enqueue descendants.
3. A GPU compute pass derives indirect dispatch dimensions from the active frontier count.
4. Leaf culling compacts visible cluster draw commands.
5. A GPU count buffer controls indexed-indirect draw submission.

D3D12 and Vulkan implement this path on the RTX 4060. Capacity and command-reference checks are explicit. CPU flat/hierarchy oracles and GPU readback enforce no false negatives; conservative extra visibility is permitted. Renderer tests cover repeated frames, scene/transform rebuilds, camera-driven renderer-owned LOD and presented pixels.

Focused fixture: 100 hierarchy nodes, 58 visited, 27 visible nodes, 5 levels; 17 of 296 clusters submitted; one GPU count-buffer indirect draw. This is a correctness/work-efficiency fixture, not a paired performance measurement.

The older GPU implementation report retains the filename `black-mesh-spike-d-gpu-driven-culling.md` for historical provenance. The formal milestone remains Spike C.

## 8. Benchmark findings — do not overstate

### GPU hierarchy fanout sensitivity

RTX 4060 Laptop GPU, Release capture. Absolute p50 intervals:

| Fanout | D3D12 compute p50 | D3D12 GPU-frame p50 | Vulkan compute p50 | Vulkan GPU-frame p50 |
|---:|---:|---:|---:|---:|
| 2 | 32.768 µs | 76.800 µs | 35.968 µs | 89.664 µs |
| 4 | 20.480 µs | 65.536 µs | 22.880 µs | 76.512 µs |
| 8 | 15.360 µs | 59.392 µs | 18.368 µs | 75.872 µs |
| 16 | 12.288 µs | 57.344 µs | 15.808 µs | 69.888 µs |

Fanout 2→16 reduces measured compute interval by 62.5% on D3D12 and 56.1% on Vulkan; GPU-frame interval falls 25.3% and 22.1%. This is sensitivity in the historical all-nodes-dispatch workload, not a culling speedup. There is no matched no-culling/direct-draw baseline. The historical workload has 131,072 triangles / 2,048 clusters, with 240 visible and 1,808 rejected.

### Spike B hierarchy and Frame Graph

Spike B Release hierarchy build p50 values were approximately 0.5318 ms (fanout 4), 0.5152 ms (fanout 8) and 0.5207 ms (fanout 16), with 45 observations per fanout. No decisive CPU latency winner emerged. Frame Graph paired 20k shared-static tests showed GPU p50 about 7.5% higher on D3D12 and 3.1% higher on Vulkan in graph mode; CPU differences were within noise. No graph performance win or production VRAM reduction is established.

Raw captures and methodology are in `docs/benchmarks/README.md`. Do not rewrite raw rows to fit a narrative.

## 9. RHI and Frame Graph boundary

RHI v2.2 exposes D3D12/Vulkan compute/storage, direct and GPU-generated indirect dispatch, buffer transitions/copies/readback, fixed-count indexed-indirect draw and GPU count-buffer indexed-indirect draw. Indirect dispatch consumes a fresh pipeline binding snapshot and all declared storage bindings; Vulkan uses fence-recycled immutable descriptor snapshots.

Frame Graph v0.3 remains texture-only. It does not declare buffers, derive buffer hazards, schedule compute passes or allocate/alias buffer resources. Having a low-level RHI operation does not mean the graph understands it.

Vulkan shader ingestion currently supports registered canonical GLSL sources matched to build-time SPIR-V modules. General arbitrary runtime shader ingestion is open.

## 10. Current engineering conclusion and next gates

The immediate next step is to profile and optimize recursive spatial LOD construction: the 7,938-triangle 64x64 terrain fixture currently takes 24.444 s to build and 46 ms to validate. Then harden the integrated GPU LOD path for adversarial capacities, zero-work, mixed-depth frontiers, multi-view policy, device loss and fence-safe lifetimes. Retain the CPU runtime as oracle/fallback. Measure shared atlas caching and the complete GPU path against the previous CPU-selected-mesh path. After these gates, extend seams/attributes, HZB, production asset ingestion, residency/streaming and the 10M+ acceptance scene.

Then harden curved/multi-patch seams and attribute semantics, improve base cluster tail quality, build production asset ingestion/payload, add HZB and visibility/material rendering, and implement virtualized streaming/residency. The ≥10M-triangle no-manual-LOD acceptance scene remains a required proof point.

See `docs/BACKEND_OPEN_TASKS.md` for the ordered backlog and `docs/NEXT.md` for the exact next continuation point.
