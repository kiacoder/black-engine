# Black Engine handoff — 2026-11-15 (Wave 4: Black-Mesh Spike B)

> Current implementation snapshot: CURRENT_STATUS.md. Authoritative open-task ledger: BACKEND_OPEN_TASKS.md.

## Scope

Continued Black-Mesh Phase 1.1 after Spike A. This checkpoint implements and measures Spike B's bottom-up cluster hierarchy. It does not close the broader Black-Mesh campaign.

## Delivered

- Added engine/black_mesh_hierarchy.h and .cpp, a deterministic indexed tree-shaped DAG over immutable Spike-A leaf clusters.
- Added typed leaf/node child references, configurable fanout 2–16, stable bottom-up grouping, singleton promotion (no unary nodes), postorder node indices, typed root, and exact descendant-leaf counts.
- Defined exact bound/error semantics: exact union AABB; parent sphere around that AABB using double intermediates and outward float rounding; maxChildSphereReach as a distinct immediate-child bound-sphere metric (leaf child spheres are derived from AABBs, internal children use their conservative node spheres); geometricError as maximum inherited child error, with no merge-induced error.
- Added validation for cluster spans, local indices, source triangle references, finite vertices/metrics, ordered AABBs, vertex containment, and numeric overflow. Build publication is transactional.
- Added tests/black_mesh_hierarchy_tests.cpp, including actual Spike-A output, fanouts 2/3/4/8/16, deterministic refs, leaf coverage, conservative bounds, inherited error, single leaf, degenerate geometry, disconnected clusters, large finite coordinates, overflow rejection, malformed input, and transactional failure.
- Added tools/benchmark/black_mesh_hierarchy_spike.cpp and captured Release output at docs/benchmarks/2026-11-15-black-mesh-spike-b.txt.
- Added research/black-mesh-spike-b-cluster-hierarchy.md and indexed it in research/README.md.
- Updated CMakeLists.txt, docs/MASTER_PLAN.md, docs/CURRENT_STATUS.md, and docs/BACKEND_OPEN_TASKS.md.

## Benchmark verdict

131,072 source triangles / 66,049 vertices -> 2,048 Spike-A leaves. MSVC 18.11 Release; three warmup rounds + 15 measured rounds, all fanouts rotated/alternated each round.

- Fanout 2: 0.633 ms p50 / 0.920 ms max; 163,772 B hierarchy metadata.
- Fanout 3: 0.595 / 0.822 ms; 90,188 B.
- Fanout 4: 0.546 / 0.643 ms; 65,564 B.
- Fanout 8: 0.521 / 0.930 ms; 37,484 B.
- Fanout 16: 0.527 / 0.870 ms; 26,252 B.

The flat leaf descriptors are 147,456 B; the base leaf payload plus descriptors is 4,306,736 B. Hierarchy metadata is additive. Fanout 16 increases that total by 26,252 B (+0.609%); fanout 8 adds 37,484 B (+0.871%). No allocator slack, serialization padding, or GPU memory is included.

Fanouts 8 and 16 had similar CPU build p50 (0.521/0.527 ms) in this one regular-grid benchmark; their observed maxima were noisy and are not p95 estimates. Fanout 16 is the smallest metadata option, but culling selectivity and traversal cost are not measured. Keep API default fanout 4 until Spike C measures GPU traversal.

## Semantics and limits — do not overclaim

This is a tree-shaped DAG, not a shared-child DAG: each leaf is referenced once and no node has multiple parents. There is no child deduplication, proxy geometry, mesh simplification, LOD, renderer integration, GPU traversal, GPU speedup, VRAM reduction, or 10M-triangle result. geometricError remains zero for lossless Spike-A leaves; maxChildSphereReach is not a simplification error. The hierarchy adds metadata and does not compress or replace leaf payload.

## Verification

- Full Debug build: succeeded.
- Debug CTest: 26 registered, 25 enabled passed, 0 failed; rhi_vulkan_igpu remains disabled due the existing documented Intel Vulkan driver crash.
- Full Release build: succeeded.
- Release CTest: 26 registered, 25 enabled passed, 0 failed; same documented disabled test.
- git diff --check: passed at final audit.
- Release benchmark completed all five fanout configurations.
- No commit or push.

## Worktree discipline

No reset, clean, checkout, commit, or push was performed. All pre-existing uncommitted user changes were preserved. Spike B changes remain uncommitted for review.
