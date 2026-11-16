# Black Engine handoff — 2026-11-15 (Wave 5: Black-Mesh Spike C CPU reference)

> Current implementation snapshot: CURRENT_STATUS.md. Authoritative open-task ledger: BACKEND_OPEN_TASKS.md.

## Scope and verdict

Continued the Black-Mesh campaign after Spike B. Implemented a conservative CPU hierarchy frustum culler and a flat CPU oracle. This is a **CPU reference slice only**. GPU cluster culling, depth-pyramid occlusion, indexed-indirect drawing, and renderer integration remain open because the existing public RHI/frame-graph contracts do not expose the required buffer/compute/indirect operations.

## Machine and backend facts

- Authorized Windows development machine accessible at C:\Users\kiacoder\black-engine.
- Hardware inventory: NVIDIA GeForce RTX 4060 Laptop GPU and Intel RaptorLake-S UHD integrated graphics visible in Vulkan enumeration.
- Existing D3D12 and Vulkan native graphics integration CTests passed in Debug and Release. Existing Intel Vulkan iGPU test remains disabled due its documented driver crash.
- These are existing graphics tests only. No Black-Mesh culling/compute/indirect operation was executed on GPU.

## Implemented

- engine/black_mesh_culling.h/.cpp: six explicit frustum planes, dot(normal, point)+distance >= 0 convention, coefficient scaling, conservative AABB support-vertex rejection with a floating-point margin, hierarchy traversal, flat oracle, deterministic source-order output, traversal stats, invalid input rejection, immediate parent/child AABB containment checks before subtree rejection.
- tests/black_mesh_culling_tests.cpp: fanout 2/3/4/8/16 oracle comparisons; full/empty/tangent frusta; single-leaf; degenerate; disconnected; extreme finite coordinates; invalid frustum; invalid hierarchy span; non-conservative parent bounds; non-finite/inverted bounds; transactional failure.
- tools/benchmark/black_mesh_culling_spike.cpp: Release CPU benchmark with flat oracle and fanouts 2/4/8/16, 3 warmups, 15 measured rounds, rotating fanout order and alternating flat-path placement.
- Raw benchmark: docs/benchmarks/2026-11-15-black-mesh-spike-c-cpu.txt.
- Research: research/black-mesh-spike-c-culling.md; research/README.md indexed.
- Updated CMakeLists.txt, docs/MASTER_PLAN.md, docs/CURRENT_STATUS.md, docs/BACKEND_OPEN_TASKS.md.

## Contract

Frustum planes are supplied by the caller in the same coordinate space as cluster AABBs. The culler does not extract planes from a matrix or apply object transforms. For each plane, the positive AABB support vertex is tested; rejection occurs only when its maximum signed distance is strictly below a scale-relative floating-point margin. Boundary/tangent/uncertain cases remain visible. This is not geometric simplification or LOD error.

The culler validates each visited node's finite ordered bounds and child span, immediate child containment, and finite leaf vertex positions/bounds before allowing a node to reject its descendants. It counts descendants of a rejected node via descendantClusterCount. The hierarchy must be immutable output from BuildClusterHierarchy; this CPU slice is not a full recursive validator for arbitrary externally-mutated trees. The CPU flat oracle uses the same AABB predicate.

## CPU Release benchmark

16,384 synthetic one-triangle clusters on a regular 128×128 grid; 9 clusters visible. Three warmups and 15 measured samples per path; rotating fanout order; CPU wall-clock. p50 and max are reported; max is max-of-15, not p95.

| Path | Nodes | Node tests | Rejected nodes | Leaf tests | Rejected leaves | Visible | p50 | Max |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Flat | — | — | — | 16,384 | 16,375 | 9 | 0.7238 ms | 0.8811 ms |
| Fanout 2 | 16,383 | 93 | 41 | 12 | 16,375 | 9 | 0.0233 ms | 0.0347 ms |
| Fanout 4 | 5,461 | 77 | 52 | 24 | 16,375 | 9 | 0.0252 ms | 0.0439 ms |
| Fanout 8 | 2,341 | 85 | 68 | 48 | 16,375 | 9 | 0.0281 ms | 0.0643 ms |
| Fanout 16 | 1,093 | 69 | 58 | 96 | 16,375 | 9 | 0.0381 ms | 0.0548 ms |

This single sparse grid favors fanout 2 for CPU time but it creates the most nodes. No fanout change is recommended from one synthetic CPU workload. No GPU time, indirect submission, end-to-end frame, VRAM, or scalability gain is claimed.

## Why no GPU implementation

- ShaderStage is Vertex/Pixel only; PipelineDesc describes graphics pipelines only.
- IDevice has no compute pipeline, storage-buffer binding, compute dispatch, public buffer/UAV barrier, DrawIndexedIndirect, or indirect-count command.
- BufferUsage::Storage and BufferUsage::IndirectArgs are usage enum bits, not an executable backend-neutral operation path.
- FrameGraphResourceDesc owns TextureDesc and FrameGraphExecution maps TextureHandles; current graph barriers/alias handoffs are texture-only. StorageRead/StorageWrite labels do not provide buffer resources/hazards.
- An internal D3D12 UAV barrier does not create a public compute path.
- An isolated backend-specific implementation would bypass the shared RHI/graph contract. The next step must be contract work before backend work.

## Required next gates

1. Contract Owner approves compute pipeline/stage, storage-buffer descriptors/binding, dispatch, buffer state/access and synchronization, and indirect command/count-buffer semantics.
2. Extend frame graph to buffer resources/hazards and backend-neutral barriers; implement D3D12/Vulkan native states/dependencies.
3. Implement first compute cull pass on D3D12 and Vulkan and compare visible IDs/indirect args to the CPU oracle.
4. Verify actual indexed-indirect GPU execution.
5. Define depth-pyramid depth convention, reduction rule, conservative mip/footprint selection, near-plane handling, camera motion/cut invalidation, and temporal validity before occlusion implementation.
6. Measure CPU traversal, GPU culling, indirect submission, and end-to-end frame costs independently.

## Verification and repository discipline

- Full Debug build succeeded.
- Debug CTest: 27 registered; 26 enabled passed; 0 failed; one documented Intel Vulkan iGPU test disabled.
- Full Release build succeeded.
- Release CTest: 27 registered; 26 enabled passed; 0 failed; same disabled test.
- Release CPU benchmark completed; raw output captured.
- Existing D3D12/Vulkan renderer and RHI graphics tests passed; no GPU Black-Mesh test exists yet.
- git diff --check: passed; no trailing whitespace in new Spike C files; exactly one CMake culling test target and one benchmark target. Existing tracked-file CRLF normalization warnings only.
- No reset, clean, checkout, commit, or push was performed. Pre-existing uncommitted user changes were preserved. Spike C additions remain uncommitted.
