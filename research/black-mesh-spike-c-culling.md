# Black-Mesh Spike C — conservative CPU frustum reference and GPU-path audit

> Follow-on implementation status supersession (2026-11-15): the first D3D12/Vulkan GPU path used per-leaf ancestor-chain traversal; the current renderer now performs level-synchronous top-down hierarchy visibility before fixed-slot indexed-indirect rendering. See [GPU Spike D](black-mesh-spike-d-gpu-driven-culling.md) and [the closeout handoff](../docs/HANDOFF-2026-11-15-closeout.md). Compacted visible-frontier scheduling, visible-ID/count-buffer indirect, and depth-pyramid occlusion remain open.

> Historical scope: this report records the CPU correctness/measurement slice and the pre-v2.1 RHI gap audit. The GPU follow-on is documented separately in black-mesh-spike-d-gpu-driven-culling.md.

## Question

Can the Spike-B hierarchy conservatively reject whole groups of Spike-A leaf clusters against a camera frustum, and does the existing RHI/frame graph expose enough operations to execute that work on the GPU?

## Decision

**CPU hierarchy traversal is implemented and measured.** At the time of this audit, GPU culling and indirect drawing were blocked by the missing RHI surface. That gap has since been closed for the initial fixed-slot path: RHI v2.1 and D3D12/Vulkan GPU execution are implemented and verified in the follow-on Spike D report. The remaining limits are work-efficient top-down GPU frontier traversal, visible-ID compaction/count-buffer indirect, depth-pyramid occlusion, and Frame Graph buffer resources.

## Representation and correctness contract

- ClusterFrustum supplies exactly six planes. Each plane uses dot(normal, point) + distance >= 0 for inside. Coefficients may be unnormalized; all four coefficients are scaled together before evaluation.
- The caller supplies planes in the same coordinate space as the Spike-A leaf and Spike-B hierarchy AABBs. The CPU API does not extract planes from a matrix or apply an object transform.
- For each plane, the culler evaluates the AABB's positive support vertex. A box is rejected only when the maximum possible signed distance is strictly below a scale-relative floating-point margin. Boundary/tangent and numerically uncertain cases remain visible.
- The margin is 8 * DBL_EPSILON * (abs(d) + sum(abs(n_i * support_i))) after common coefficient scaling. This biases uncertainty toward visibility; it is not a geometric approximation or LOD error.
- The culler validates each visited node's child span/fanout, checks immediate child bounds containment before subtree rejection, checks finite leaf positions/bounds when encountered, rejects duplicate visited references, and accounts for rejected descendants using descendantClusterCount. The hierarchy is required to be immutable output from BuildClusterHierarchy; this CPU slice is not a full recursive validator for arbitrary externally-mutated trees. Errors encountered along the traversal fail without publishing partial output.
- CullClustersFlat is the CPU oracle. Both paths use the same conservative AABB/plane predicate; equality of their visible source-cluster indices is asserted across fanouts and adversarial fixtures.

This is frustum rejection only. It does not test triangle visibility, simplify geometry, or create a nonzero geometric error.

## Implemented

- engine/black_mesh_culling.h/.cpp: explicit six-plane contract, robust plane scaling, conservative support-vertex test, hierarchy traversal, flat oracle, deterministic source-order visible output, traversal/rejection counters, invalid-input rejection.
- tests/black_mesh_culling_tests.cpp: flat-oracle equivalence at fanouts 2/3/4/8/16; fully visible, fully rejected, tangent and boundary contact; single-leaf hierarchy; degenerate geometry; disconnected clusters; extreme finite coordinates; invalid/non-finite/zero-normal planes; invalid hierarchy spans; non-conservative parent bounds; non-finite/inverted leaf bounds; transactional failure behavior.
- tools/benchmark/black_mesh_culling_spike.cpp: Release CPU benchmark, flat oracle plus fanout 2/4/8/16, 3 warmups, 15 measured rounds, rotating fanout order and alternating flat-oracle placement.
- Raw output: docs/benchmarks/2026-11-15-black-mesh-spike-c-cpu.txt.

## Release CPU benchmark

Workload: 16,384 synthetic one-triangle leaf clusters arranged on a regular 128×128 grid; the test frustum contains 9 clusters. MSVC Release on the authorized Windows development machine. Timings are CPU wall-clock for the complete culling call, including result-vector construction and the culler's per-visited-node/leaf validity checks. The flat oracle validates/tests every leaf; the hierarchy path rejects large subtrees using conservative node bounds.

| Path | Hierarchy nodes | Node tests | Rejected nodes | Leaf tests | Rejected leaves | Visible | p50 | Max |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Flat oracle | — | — | — | 16,384 | 16,375 | 9 | 0.7238 ms | 0.8811 ms |
| Fanout 2 | 16,383 | 93 | 41 | 12 | 16,375 | 9 | 0.0233 ms | 0.0347 ms |
| Fanout 4 | 5,461 | 77 | 52 | 24 | 16,375 | 9 | 0.0252 ms | 0.0439 ms |
| Fanout 8 | 2,341 | 85 | 68 | 48 | 16,375 | 9 | 0.0281 ms | 0.0643 ms |
| Fanout 16 | 1,093 | 69 | 58 | 96 | 16,375 | 9 | 0.0381 ms | 0.0548 ms |

Three warmup rounds were excluded; each fanout and the flat path has 15 measured samples. “Max” is the largest of those 15 samples, not p95. No p95/p99 is claimed. The single sparse-grid workload favors fanout 2 for CPU time but creates the most hierarchy nodes; this is not enough evidence to change Spike-B's default fanout 4. GPU traversal, cache behavior on production geometry, and indirect submission cost remain unmeasured.

## Pre-v2.1 GPU/RHI and frame-graph audit (historical)

At the time of this audit, the public shader stages and pipeline were graphics-only; the RHI had no compute pipeline, storage binding, dispatch, buffer transition, or indexed-indirect draw methods. Storage/indirect usage bits were only descriptors. FrameGraphResourceDesc owned TextureDesc values and execution mapped TextureHandles only. This accurately records the pre-v2.1 gap; it is no longer the current implementation status.

Hardware inventory from vulkaninfo --summary showed NVIDIA GeForce RTX 4060 Laptop GPU and Intel RaptorLake-S UHD integrated graphics. The Intel Vulkan iGPU CTest remains disabled due its documented driver crash.

## Follow-on status — 2026-11-15

The initial GPU compute/storage/fixed-count indirect path is now implemented in RHI v2.1 and verified on D3D12/Vulkan. The current kernel also walks each cluster's uploaded Spike-B parent-node chain; it is not yet a work-efficient top-down frontier traversal. See [Black-Mesh GPU Spike D](black-mesh-spike-d-gpu-driven-culling.md) for the ABI, synchronization, dual CPU oracles, pixel-content verification, and exact scope.

- D3D12 and Vulkan dispatch a per-leaf ancestor-chain hierarchy culling kernel and execute GPU-generated indexed-indirect commands.
- The GPU argument readback matches the CPU flat oracle on first frame and after a scene-transform rebuild.
- Stress test: 20 of 31 clusters remain visible; 11 command slots are rejected.
- Full Debug and Release CTest: 28 enabled tests pass; one Intel Vulkan-iGPU test remains disabled.
- Frame Graph v0.3 remains texture-only; the new buffer state transitions are explicit RHI calls.
- No GPU frame-time speedup or VRAM reduction is claimed; those measurements remain open.

## Remaining gates

1. Work-efficient top-down GPU frontier traversal instead of repeated per-leaf ancestor walks.
2. Visible-ID compaction/append and capability-gated indirect count-buffer execution.
3. Frame Graph buffer resources, read/write hazards, transitions, and lifetime planning.
4. Depth-pyramid/HZB occlusion with conservative temporal validity.
5. Multi-material/multi-mesh draw metadata and per-cluster transform/material support.
6. Separate GPU compute timing, CPU reference timing, end-to-end frame cost, and actual allocation/VRAM measurements.

## Spike C historical verification snapshot

- Debug full build: succeeded.
- Debug CTest: 27 registered; 26 enabled passed; 0 failed; rhi_vulkan_igpu remains disabled.
- Release full build: succeeded.
- Release CTest: 27 registered; 26 enabled passed; 0 failed; same documented disabled test.
- Release CPU benchmark: all fanouts and flat oracle completed; raw output captured.
- Native D3D12/Vulkan existing graphics integration suites passed; no Black-Mesh GPU compute/indirect path was run.
- git diff --check: passed. New Spike C source/test/benchmark/report/raw-log/handoff files have no trailing whitespace; CMake contains exactly one culling test target and one benchmark target.
- No commit or push.
