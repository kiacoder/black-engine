# BLACK ENGINE — HANDOFF 2026-11-16 — SPIKE B CPU HIERARCHY AUDIT

> Current implementation snapshot: CURRENT_STATUS.md. Authoritative open-task ledger: BACKEND_OPEN_TASKS.md. Full Spike-B method and results: research/black-mesh-spike-b-cluster-hierarchy.md.

## Repository and preservation

- Repository: C:\Users\kiacoder\black-engine
- Branch: main
- HEAD remains 441d201 Complete Black-Mesh GPU hierarchy and RHI campaign.
- The authorized Windows workstation was online and the repository was accessible.
- No reset, clean, checkout, stash, commit, or push was performed.
- The initial uncommitted CPU LOD work (simplifier, geometric-error evaluator, one-group parent representation, projected-error selector, related tests/research/handoffs) was preserved. Existing edits to CMakeLists.txt and the competitor research report were also preserved.
- During this audit, three additional untracked files appeared at approximately 09:09: engine/black_mesh_lod_hierarchy.cpp, engine/black_mesh_lod_hierarchy.h, and tests/black_mesh_lod_hierarchy_tests.cpp. CMakeLists.txt was also expanded to register the recursive LOD library/test, and RHI D3D12/Vulkan files changed at approximately 09:10. These changes were outside Spike B and were not authored or edited by this audit. After reconfiguration, the new LOD target built and its test passed in Debug and Release; the RHI edits block full-project builds as described below.
- This audit changed the CPU hierarchy contract/publication path, hierarchy tests, the Spike-B benchmark, its raw output, and the corresponding research/status documentation. No renderer source or GPU shader was changed by this audit.

## Spike-B implementation and contract

The repository already contained the deterministic bottom-up hierarchy from the 2026-11-15 Spike-B implementation. This audit reviewed it against the current request and made the failed-build publication semantics stronger.

- Typed child references distinguish immutable leaf clusters from previously built internal nodes.
- Fanout is configurable from 2 through 16. Stable leaf-order groups are built bottom-up; singleton groups are promoted rather than wrapped in unary nodes.
- Every leaf cluster is referenced exactly once. Internal child node indices precede their parent indices. A one-leaf hierarchy uses the leaf as root.
- The structure is a tree-shaped DAG, not a shared-child DAG. It does not deduplicate a child referenced by multiple parents.
- A node AABB is the component-wise union of child AABBs.
- Its sphere center is the AABB midpoint evaluated in double and stored as float. Its radius is the maximum distance from that stored center to any AABB corner, evaluated in double and rounded outward.
- maxChildSphereReach is the maximum immediate-child distance(parent center, child bound-sphere center) + child bound-sphere radius, rounded outward. Leaf child spheres are derived from their AABBs; internal children use their conservative node spheres.
- geometricError is the maximum inherited conservative child/descendant approximation-error upper bound in mesh-space units. The node has no proxy mesh and grouping performs no simplification, so the merge contribution is exactly zero. Spike-A lossless leaves have geometricError == 0, so Spike-B nodes remain zero. maxChildSphereReach and maxEdgeLength are not geometric error.
- Validation covers fanout, empty leaves, ranges, local indices, source-triangle ID range, finite positions/metrics, nonnegative metrics, ordered AABBs, vertex containment, and numeric overflow.

### Audit fix

BuildClusterHierarchy now builds into a private local hierarchy and publishes only after success. Invalid fanout, malformed leaf data, or numeric overflow leaves the caller's previous valid hierarchy unchanged. The earlier implementation cleared output before validation, so a failed rebuild could destroy a previously valid result. New tests prove preservation for invalid-fanout and malformed-input failures.

Additional adversarial assertions reject out-of-range cluster-local indices, out-of-range source-triangle provenance, negative inherited error, and negative leaf sphere radius.

## Verification

Serialized builds used MSBuild /m:1 to limit workstation load. An earlier generated build graph, before the additional LOD target and RHI edits appeared, built and passed 32/32 enabled tests in both configurations. That graph was superseded after CMake reconfiguration to include the newer working-tree changes.

- Current CMake graph: 34 tests registered, 33 enabled; rhi_vulkan_igpu remains disabled for the documented Intel Vulkan driver crash.
- Current full Debug build: **blocked** in uncommitted RHI changes. D3D12 fails at rhi_d3d12.cpp:1751–1752 because gpuTimestampFenceValues_ and gpuTimestampWritten_ are mutated through a const-qualified method/context. Debug also reports Vulkan array-indexing/any_of errors in rhi_vulkan.cpp around lines 325–352, 1555, 1769, 1794, and 2376.
- Current full Release build: **blocked** by the same D3D12/Vulkan const-qualified GPU-timestamp state mutations (rhi_d3d12.cpp:1751–1752; rhi_vulkan.cpp:2410–2411).
- Current Black-Mesh focused CTest: 8/8 passed in Debug and 8/8 passed in Release, including black_mesh_hierarchy and the newly registered black_mesh_lod_hierarchy test.
- Full CTest was not run against the current graph because the full build failed; stale RHI/renderer binaries would not constitute valid verification.
- git diff --check passed; the research report, handoff, and raw benchmark file also have no trailing whitespace.
- The RHI files were not modified by this audit. Additional working-tree edits to engine/renderer.cpp, engine/renderer.h, engine/shaders/black_mesh_* and tests/renderer_gpu_culling_tests.cpp appeared during the run; they were left untouched and are not verified by this Spike-B audit because the current full build stops in RHI compilation. No workstation crash occurred.

## Release benchmark

Raw output: docs/benchmarks/2026-11-16-black-mesh-spike-b-audit.txt.

- MSVC 18.11 Release.
- 66,049 source vertices / 131,072 source triangles, built into 2,048 Spike-A leaves at the 64-triangle cap.
- Three run blocks; each has three warmups and 15 measured rounds.
- Every round runs all five fanouts; start position rotates and direction alternates across rounds/run blocks.
- 45 measured observations per fanout; p50 is the median of 45; max is the largest of 45, not p95.
- Same-run/same-round paired ratios are reported against the fanout-4 API default.
- The timed interval covers hierarchy construction only. No renderer/GPU time is included.

| Fanout | Nodes | Child refs | p50 / max ms | Paired p50 ratio vs 4 | Logical hierarchy metadata | Logical total overhead | Reserved hierarchy metadata | Reserved total overhead |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 2 | 2,047 | 4,094 | 0.6084 / 2.1220 | 1.1340× | 163,824 B | +3.804% | 196,696 B | +3.995% |
| 3 | 1,025 | 3,072 | 0.5630 / 1.9537 | 1.0637× | 90,240 B | +2.095% | 97,064 B | +1.972% |
| 4 | 683 | 2,730 | 0.5318 / 0.9291 | 1.0000× | 65,616 B | +1.524% | 74,344 B | +1.510% |
| 8 | 293 | 2,340 | 0.5152 / 1.2453 | 0.9708× | 37,536 B | +0.872% | 39,472 B | +0.802% |
| 16 | 137 | 2,184 | 0.5207 / 1.8855 | 0.9576× | 26,304 B | +0.611% | 28,272 B | +0.574% |

Flat baseline: 4,159,280 B logical leaf data + 147,456 B cluster descriptors + 96 B ClusteredMesh object = 4,306,832 B logical total. Capacity-reserved baseline is 4,923,178 B. The hierarchy object size is 64 B and is included in hierarchy metadata. Vector capacities are counted for reserved totals. Allocator bookkeeping, heap fragmentation, serialization padding, GPU upload alignment, and GPU residency are excluded.

Fanout 16 minimizes metadata. Fanouts 8 and 16 have close p50 times (0.5152 and 0.5207 ms), and the maxima are noisy. The benchmark does not measure traversal work, culling selectivity, GPU bandwidth, or renderer performance. Keep fanout 4 as the API default until representative traversal measurements support a change.

## Limits and open work

- The hierarchy remains a one-parent-per-node tree-shaped DAG; shared-child deduplication is not implemented.
- No parent proxy geometry is produced by Spike B. The separate CPU parent-representation/LOD work remains an isolated one-group builder and is not recursively wired into this hierarchy or renderer.
- No crack-free neighbor transitions, complete material/attribute semantics, production asset serialization, streaming, or 10M-triangle result is proven here.
- No GPU speedup, VRAM reduction, or optimal runtime fanout is claimed.
- Renderer visibility-buffer rasterization, HZB occlusion, compacted visible-frontier scheduling, and end-to-end performance proof remain separate Black-Mesh milestones.

## Files updated by this audit

- engine/black_mesh_hierarchy.h
- engine/black_mesh_hierarchy.cpp
- tests/black_mesh_hierarchy_tests.cpp
- tools/benchmark/black_mesh_hierarchy_spike.cpp
- docs/benchmarks/2026-11-16-black-mesh-spike-b-audit.txt
- docs/benchmarks/README.md
- research/black-mesh-spike-b-cluster-hierarchy.md
- research/README.md
- docs/MASTER_PLAN.md
- docs/CURRENT_STATUS.md
- docs/BACKEND_OPEN_TASKS.md
- docs/HANDOFF-2026-11-16-black-mesh-spike-b-audit.md

## Worktree / commit status

All audit changes remain uncommitted. HEAD is unchanged at 441d201. No push was attempted. Pre-existing modified and untracked CPU LOD work remains in the worktree for review.
