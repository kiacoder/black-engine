# Black-Mesh Spike C — conservative CPU frustum reference and GPU-path audit

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

> Follow-on implementation and measurement status (2026-11-16): formal Phase 1.1 Spike C now runs compacted visible-frontier GPU hierarchy traversal, GPU-generated indirect dispatch, visible-command compaction and GPU count-buffer indexed-indirect drawing on D3D12/Vulkan. The Release campaign measured GPU compute, indirect-draw, whole-command-list, CPU Render, and CPU indirect-record costs across fanouts 2/4/8/16. HZB remains design-only because sampled-texture compute bindings are not in the current RHI. See [GPU implementation detail](black-mesh-spike-d-gpu-driven-culling.md) and [the consolidated findings](BLACK_MESH_FINDINGS.md). Compacted visible-frontier scheduling and count-buffer indirect submission are now implemented; depth-pyramid occlusion remains open.

> Historical scope: this report records the CPU correctness/measurement slice and the pre-v2.1 RHI gap audit. The GPU follow-on is documented separately in black-mesh-spike-d-gpu-driven-culling.md.

## Question

Can the Spike-B hierarchy conservatively reject whole groups of Spike-A leaf clusters against a camera frustum, and does the existing RHI/frame graph expose enough operations to execute that work on the GPU?

## Decision

**CPU hierarchy traversal and the formal Spike C GPU/indirect vertical slice are implemented.** The earlier RHI gap is closed for D3D12/Vulkan compute, storage buffers, explicit transitions, readback, and fixed-count indexed-indirect execution. The renderer now propagates only compacted visible hierarchy frontiers, generates dispatch dimensions on the GPU, compacts visible cluster commands and executes a GPU count-buffer indirect draw. Release GPU timings are measured on the RTX 4060 Laptop GPU; they establish absolute cost and fanout sensitivity, not a culling speedup because no direct/no-culling baseline was run. Remaining limits are sampled-texture HZB, FrameGraph buffer resources, GPU-resident multi-resolution LOD traversal, and production multi-mesh/material integration.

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
- Historical raw output: docs/benchmarks/2026-11-15-black-mesh-spike-c-cpu.txt.
- Current three-block Release CPU reference output: docs/benchmarks/2026-11-16-black-mesh-spike-c-cpu.txt.
- Formal Spike C GPU raw samples: docs/benchmarks/2026-11-16-black-mesh-spike-c-gpu-d3d12.txt and docs/benchmarks/2026-11-16-black-mesh-spike-c-gpu-vulkan.txt.

## Release CPU benchmark

Workload: 16,384 synthetic one-triangle leaf clusters arranged on a regular 128×128 grid; the test frustum contains 9 clusters. MSVC Release on the authorized Windows development machine. Timings are CPU wall-clock for the complete culling call, including result-vector construction and the culler's per-visited-node/leaf validity checks. The flat oracle validates/tests every leaf; the hierarchy path rejects large subtrees using conservative node bounds.

| Path | Hierarchy nodes | Node tests | Rejected nodes | Leaf tests | Rejected leaves | Visible | p50 | Max |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Flat oracle | — | — | — | 16,384 | 16,375 | 9 | 0.7238 ms | 0.8811 ms |
| Fanout 2 | 16,383 | 93 | 41 | 12 | 16,375 | 9 | 0.0233 ms | 0.0347 ms |
| Fanout 4 | 5,461 | 77 | 52 | 24 | 16,375 | 9 | 0.0252 ms | 0.0439 ms |
| Fanout 8 | 2,341 | 85 | 68 | 48 | 16,375 | 9 | 0.0281 ms | 0.0643 ms |
| Fanout 16 | 1,093 | 69 | 58 | 96 | 16,375 | 9 | 0.0381 ms | 0.0548 ms |

Three warmup rounds were excluded; each fanout and the flat path has 15 measured samples. “Max” is the largest of those 15 samples, not p95. No p95/p99 is claimed. The single sparse-grid workload favors fanout 2 for CPU time but creates the most hierarchy nodes; this is not enough evidence to change Spike-B's default fanout 4. GPU traversal and indirect submission were measured in the 2026-11-16 formal Spike C follow-on below; production-geometry cache behavior and a direct/no-culling baseline remain unmeasured.

## Pre-v2.1 GPU/RHI and frame-graph audit (historical)

At the time of this audit, the public shader stages and pipeline were graphics-only; the RHI had no compute pipeline, storage binding, dispatch, buffer transition, or indexed-indirect draw methods. Storage/indirect usage bits were only descriptors. FrameGraphResourceDesc owned TextureDesc values and execution mapped TextureHandles only. This accurately records the pre-v2.1 gap; it is no longer the current implementation status.

Hardware inventory from vulkaninfo --summary showed NVIDIA GeForce RTX 4060 Laptop GPU and Intel RaptorLake-S UHD integrated graphics. The Intel Vulkan iGPU CTest remains disabled due its documented driver crash.

## Follow-on status — 2026-11-16

The initial per-leaf ancestor-chain kernel has been superseded by level-synchronous top-down hierarchy visibility. D3D12/Vulkan pack nodes root-to-leaf, dispatch once per depth, propagate parent visibility, then dispatch a leaf kernel that emits fixed-slot indexed-indirect commands. This is not a compacted visible frontier: every node in each depth is still dispatched. See [Black-Mesh GPU Spike D](black-mesh-spike-d-gpu-driven-culling.md) for the ABI, synchronization, dual CPU oracles, pixel-content verification, and backend details.

- CPU flat and hierarchy visible-cluster sets must agree exactly. GPU command readback is checked one-sided: every CPU-visible cluster must remain GPU-visible, while extra GPU-visible clusters are accepted as conservative false positives because the float32 shader uses a wider boundary margin. Integration tests cover repeated-frame state reuse, transform rebuild, frustum-edge and near-plane camera cases, and presented pixels.
- The stress fixture retains 20 of 31 clusters and rejects 11 command slots; the separate Release fanout fixture retains 240 of 2,048 clusters.
- At the formal Spike C run, full Debug and Release CTest had 35 registered / 34 enabled tests and all enabled tests passed; one Intel Vulkan-iGPU test remained disabled for the documented driver crash. The later independent audit after recursive spatial-LOD registration is recorded below.
- Frame Graph v0.3 remains texture-only; buffer state transitions are explicit RHI calls. The compute contract has storage-buffer bindings but no sampled-image/texture binding, so HZB remains design-only.
- Absolute CPU reference, GPU compute, indirect-draw, CPU indirect-record, and whole-command-list timings were measured on the RTX 4060 Laptop GPU. No direct/no-culling speedup, VRAM reduction, or HZB correctness claim is made.

## Independent verification audit — 2026-11-16

The raw D3D12/Vulkan benchmark files were independently parsed: 180 measured samples per backend, 45 per fanout; the recorded p50/max values match the report. `nvidia-smi` and `vulkaninfo --summary` confirm the RTX 4060 Laptop GPU is available as a discrete Vulkan device (driver 596.49), alongside Intel UHD. The benchmark source explicitly selects NVIDIA for both native backends.

A fresh CMake reconfigure and serialized Debug/Release builds both succeeded. The final CTest inventory is 36 registered / 35 enabled: all 35 pass in both configurations, and `rhi_vulkan_igpu` is disabled. An intermediate run during active edits to the separate uncommitted recursive CPU LOD target failed that test; after the existing worktree update, the final Debug/Release rerun passed. No files in that subsystem were changed by this audit. `black_mesh_hierarchy`, `black_mesh_culling`, `renderer_gpu_culling_d3d12`, and `renderer_gpu_culling_vulkan` pass in both configurations. `git diff --check` passes with only line-ending notices.

The GPU benchmark remains a measurement of absolute compute, indirect-draw, CPU recording, and whole-command-list costs on one high-rejection regular grid. No direct/no-culling baseline, HZB, VRAM delta, or end-to-end speedup is established.

## Remaining gates

1. Work-efficient top-down GPU frontier traversal instead of repeated per-leaf ancestor walks.
2. Visible-ID compaction/append and capability-gated indirect count-buffer execution.
3. Frame Graph buffer resources, read/write hazards, transitions, and lifetime planning.
4. Depth-pyramid/HZB occlusion with conservative temporal validity.
5. Multi-material/multi-mesh draw metadata and per-cluster transform/material support.
6. Direct/no-culling baseline and broader spatial/visibility workloads; actual allocation/VRAM measurements; longer in-flight resource lifetime/teardown stress. CPU reference, GPU compute, indirect-draw, CPU recording, and whole-command-list timings are now measured for the first grid fixture.

## Spike C historical verification snapshot

- Debug full build: succeeded.
- Debug CTest: 27 registered; 26 enabled passed; 0 failed; rhi_vulkan_igpu remains disabled.
- Release full build: succeeded.
- Release CTest: 27 registered; 26 enabled passed; 0 failed; same documented disabled test.
- Release CPU benchmark: all fanouts and flat oracle completed; raw output captured.
- Native D3D12/Vulkan existing graphics integration suites passed; no Black-Mesh GPU compute/indirect path was run.
- git diff --check: passed. New Spike C source/test/benchmark/report/raw-log/handoff files have no trailing whitespace; CMake contains exactly one culling test target and one benchmark target.
- No commit or push.


## 2026-11-16 formal Spike C GPU verification and measurement

The formal Phase 1.1 Spike C is GPU cluster culling plus indexed-indirect drawing. The existing [GPU implementation report](black-mesh-spike-d-gpu-driven-culling.md) retains the ABI and backend implementation detail; this section records the current CPU/GPU benchmark evidence.

- The renderer uses the Spike-A lossless leaves and Spike-B conservative hierarchy. D3D12 and Vulkan execute one hierarchy dispatch per depth, then a leaf dispatch, then one fixed-count indexed-indirect draw. All nodes at each level are dispatched; parent visibility gates child AABB tests but does not compact the dispatch list.
- GPU-generated command readback is checked cluster-by-cluster for no false negatives against the CPU flat oracle; conservative extra GPU-visible clusters are allowed. The CPU flat and hierarchy oracle sets must agree exactly. D3D12/Vulkan integration tests pass in Debug and Release and verify repeated-frame state reuse, scene-transform rebuild, frustum-edge and near-plane camera cases, and non-empty presented pixels.
- CPU culling adversarial tests cover degenerate geometry, disconnected clusters, large finite coordinates, tangent/boundary cases, invalid/non-finite planes and bounds, malformed hierarchy spans, and transactional failure. The GPU integration scene uses valid clustered cube geometry; it does not execute HZB tests.
- Release CPU benchmark: 512×512 grid, 524,288 triangles, 16,384 leaves, 23 visible. Across three blocks (15 measured pairs per fanout per block), fanout 2 hierarchy p50 is 0.0286 ms versus flat p50 0.1699 ms (paired hierarchy/flat p50 0.1605); fanout 16 is 0.0543 ms. Fanout 2 wins this high-rejection CPU fixture; this does not select a global runtime fanout.
- Release GPU benchmark: 256×256 grid, 131,072 triangles, 2,048 clusters, 240 visible and 1,808 rejected. Three blocks × 15 measured samples per fanout/backend, with five warmups per run and rotating/alternating fanout order. On D3D12, fanout 2→16 GPU compute p50 moved 32.768→12.288 µs and whole-command-list GPU p50 76.800→57.344 µs. On Vulkan, compute p50 moved 35.968→15.808 µs and GPU frame p50 89.664→69.888 µs. The GPU indirect-draw interval remained around 21–22 µs. These are absolute costs/fanout sensitivity only; no direct baseline or GPU-culling speedup is claimed.
- Full Debug and Release builds passed after CMake reconfiguration. CTest: 35 registered, 34 enabled passed, zero failures in each configuration; `rhi_vulkan_igpu` remains disabled for the documented Intel driver crash.
- Hardware: NVIDIA GeForce RTX 4060 Laptop GPU (8,188 MiB reported; driver 596.49), explicitly selected for D3D12/Vulkan. No VRAM delta was measured.

### HZB design contract — not implemented

The existing right-handed perspective matrix maps near depth to 0 and far depth to 1; D3D12/Vulkan clear depth to 1.0 and use LESS, so the current convention is forward-Z. A future HZB must max-reduce depth. A candidate may be rejected only when its nearest projected depth is farther than the maximum HZB depth of every texel overlapped by its conservative projected rectangle plus epsilon. Expand the rectangle by at least one pixel, select a mip where the rectangle covers at most 2×2 texels, and sample all covered texels rather than corners only. Clear depth 1.0, invalid samples, screen-boundary uncertainty, non-finite projection, clip-space w ≤ 0, and near-plane intersections all fail open (visible). Odd mip dimensions must include every valid child in the max reduction.

The first implementation should consume a same-frame pyramid produced after an opaque depth prepass and before cluster culling. Previous-frame HZB is out of scope until conservative reprojection and invalidation are proven; camera cuts, projection/FOV changes, viewport resize, depth-convention changes, invalid motion, and disocclusion uncertainty must invalidate history. The current RHI compute contract exposes storage-buffer bindings but no sampled-image/texture bindings, and Frame Graph v0.3 is texture-only with no buffer hazards/lifetimes. Therefore HZB is deliberately deferred; no depth-pyramid edge-case test or correctness/performance claim is made.

See [the consolidated findings](BLACK_MESH_FINDINGS.md) and the raw logs in `docs/benchmarks/`.

## 2026-11-16 compacted-frontier and count-buffer update — current state

The earlier follow-on and measurement sections above are retained as historical evidence for the level-synchronous implementation and its fanout benchmark. They are superseded for current implementation status by the following later commits:

- 75788b0: per-depth compacted visible-node frontier on D3D12/Vulkan. Rejected parents do not enqueue their descendants.
- 52a4400: GPU-generated dispatch dimensions based on the active frontier count, consumed through DispatchIndirect.
- 8d3c8c1: native count-buffer indexed-indirect draw support through SupportsIndirectDrawCount and DrawIndexedIndirectCount.
- The leaf stage compacts visible cluster commands; the GPU-generated command count controls final indirect submission.
- Focused 100-node/296-cluster renderer fixture: 58 hierarchy nodes visited, 27 visible nodes, 5 levels; 17 clusters submitted; one count-buffer indirect draw. CPU oracle, repeated-frame, scene rebuild and presented-pixel checks pass.
- Renderer-owned CPU continuous LOD is now integrated per entity and exercised on D3D12/Vulkan. It updates from camera/view/projection and uploads selected geometry only when the frontier changes.
- The persistent multi-resolution GPU LOD atlas builder is a separate CPU-side foundation. It is not yet uploaded or consumed by GPU LOD traversal.

Current full Debug and Release builds pass. Each full CTest run registers 39 tests: 38 enabled pass, zero fail, and rhi_vulkan_igpu remains disabled. See docs/CURRENT_STATUS.md for the canonical state and docs/NEXT.md for the next GPU LOD integration task.

HZB, Frame Graph buffer resources, visibility-buffer/material resolve, production multi-material ingestion, streaming/residency and the 10M-triangle acceptance scene remain open. No Nanite parity, end-to-end speedup or VRAM saving is claimed.