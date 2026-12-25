# Black-Mesh GPU Spike D — GPU hierarchy culling and indexed-indirect rendering

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

> **Product context:** This is one verified foundation milestone toward [Black-Mesh](BLACK_MESH_VISION.md), Black Engine's virtualized geometry crown subsystem, with Nanite as an aspirational research reference, not a demonstrated equivalent. It is not the product definition or the completion of Black-Mesh. The full subsystem includes GPU-driven visibility, visibility-buffer rasterization/material resolve, continuous LOD, occlusion, virtualized streaming/residency, production asset integration, tools, and measured end-to-end performance.
>
> **Status supersession (2026-11-16):** the original per-leaf ancestor-chain implementation and Wave 10 investigation described in the historical sections below were superseded by the verified level-synchronous top-down hierarchy path. Release CPU/GPU timings and fanout sensitivity are now measured on the RTX 4060; no direct-baseline speedup or VRAM reduction is claimed. See [the formal Spike C handoff](black-mesh-spike-c-culling.md) for current verification and raw logs.

**Date:** 2026-11-15
**Status:** Implemented and hardware-verified on D3D12 and Vulkan (RTX 4060 Laptop GPU); absolute GPU timing measured 2026-11-16.
**Naming note:** This campaign was called “GPU Spike D” in the working handoff. In the formal MASTER_PLAN.md numbering, GPU cluster culling is Phase 1.1 Spike C; formal Spike D remains visibility-buffer/deferred-material resolve.

## 1. Result

Black Engine now performs actual GPU-driven, level-synchronous top-down hierarchy visibility and indexed-indirect rendering on D3D12 and Vulkan:

1. Build a world-space aggregate mesh from the current scene.
2. Run the deterministic Spike-A cluster builder (64 triangles maximum per cluster, spatial ordering).
3. Promote the flattened cluster-local uint16 index stream to the RHI's R32_UINT index-buffer format.
4. Build the deterministic Spike-B hierarchy, validate parent links, reorder nodes root-to-leaf, remap parent indices, and split nodes into depth-level buffers.
5. Dispatch the hierarchy-visibility compute kernel once per depth. Each node consumes parent visibility, performs a conservative AABB/frustum test when eligible, and writes its visibility.
6. Dispatch the leaf-cull kernel. Each cluster consumes parent-node visibility, tests its leaf bounds, and writes one 20-byte indexed-indirect command. Rejected clusters receive zero index/instance counts.
7. Submit one DrawIndexedIndirect call for the complete clustered mesh.
8. The CPU flat and hierarchy visible sets must agree exactly. GPU command readback is checked one-sided: every CPU-visible cluster must remain GPU-visible; conservative extra GPU-visible clusters are allowed because the float32 kernel uses a wider boundary margin. Integration tests also cover repeated-frame resource-state reuse, scene-transform rebuild, and presented pixels.

This is level-synchronous top-down propagation, not yet a compacted visible frontier: all nodes in each depth are dispatched, including nodes whose parent was rejected.

The GPU path is not a CPU emulation. Both backends create native compute pipelines, dispatch on the graphics queue, transition real storage/indirect buffers, and consume GPU-written arguments through native indexed-indirect commands.

## 2. RHI v2.1 surface

Added to the shared contract:

- ComputePipelineHandle, ShaderStage::Compute, StorageBufferAccess, ComputeStorageBindingDesc, and ComputePipelineDesc.
- MemoryResidency::Readback and whole-buffer BufferState.
- DrawIndexedIndirectArgs, statically locked to 20 bytes and ABI-compatible with D3D12_DRAW_INDEXED_ARGUMENTS and VkDrawIndexedIndirectCommand.
- SupportsCompute, SupportsStorageBuffers, SupportsIndirectDraw, CreateComputePipeline, BindComputePipeline, BindStorageBuffer, Dispatch, TransitionBuffer, CopyBuffer, ReadBuffer, and DrawIndexedIndirect.
- DeviceLocal initial-data uploads and staged UpdateBuffer for DeviceLocal+CopyDestination resources in Undefined state.

D3D12 maps declared read/write bindings to compute root SRV/UAV descriptors, uses UAV-capable DeviceLocal resources and native resource/UAV barriers, creates a 20-byte indexed-draw command signature, and uses a D3D12 readback heap.

Vulkan creates descriptor-set layouts/pools and compute pipelines, updates per-frame descriptor sets, emits VkBufferMemoryBarrier dependencies, dispatches with vkCmdDispatch, draws with vkCmdDrawIndexedIndirect, and reads from host-visible coherent memory after a transfer-to-host dependency.

Unsupported backends return unsupported. The engine checks complete RHI-path support rather than inferring it from a capability tier's API-level compute feature.

## 3. GPU data ABI

| Resource | Layout | Purpose |
|---|---|---|
| Cluster input | 48 bytes: vec4 boundsMin, vec4 boundsMax, uvec4 draw | AABB plus index count, first index, vertex offset, parent-node index |
| Hierarchy node | 48 bytes: vec4 boundsMin, vec4 boundsMax, uvec4 meta | Conservative node AABB, parent-node index, level |
| Frustum | 6 × vec4 = 96 bytes | Left/right/bottom/top/near/far planes |
| Parameters | two uint32_t values | Cluster count and hierarchy node count |
| Indirect arguments | 20 bytes/cluster | index count, instance count, first index, signed vertex offset, first instance |
| Readback | clusterCount × 20 bytes | First-frame/rebuild CPU oracle |

The GPU index buffer is R32_UINT. Spike-A's uint16 cluster-local indices are explicitly promoted; no reinterpret-cast or stride mismatch is used. firstInstance is currently zero. There is no per-cluster draw-metadata lookup in this first path.

## 4. Kernel and command flow

- Workgroup size: 64 invocations.
- The hierarchy kernel owns one node ID per invocation. The renderer uploads Spike-B node AABBs, parent indices, and depth-level node lists. It dispatches once per depth: each node reads parent visibility (the root uses a visible sentinel), performs a conservative AABB/frustum test when the parent is visible, and writes one visibility value. Nodes below a rejected parent are still dispatched but skip the plane tests.
- After all hierarchy levels complete, the leaf kernel owns one cluster ID per invocation. Each leaf reads its parent-node visibility, tests its own AABB only when the parent is visible, and writes one indexed-indirect command.
- For each of six planes, choose the AABB positive support vertex from the plane normal; boundary/numerical uncertainty is biased toward visible.
- If a parent or leaf is outside any plane, write a zero-index/zero-instance command; otherwise write the cluster's indexed draw arguments.
- This is level-synchronous top-down hierarchy propagation, not a compacted visible frontier: all nodes in every depth are dispatched, even when a parent was rejected. It avoids repeating the full ancestor chain for every leaf, but does not yet compact visible nodes or reduce dispatch count to the visible frontier.
- Fixed command count is the CPU-known cluster count. No GPU append buffer, visible-ID compaction, indirect count buffer, or DrawIndexedIndirectCount is used.

Per frame:
- Update the DeviceLocal frustum buffer through the staging path while its state is Undefined.
- Transition cluster/hierarchy/frustum/params to StorageRead and arguments to StorageWrite.
- Bind the compute pipeline and five storage buffers, dispatch, then transition arguments to IndirectArgument.
- Render the complete aggregate mesh with one indexed-indirect call.
- On first frame/rebuild only: transition arguments to CopySource, copy to Readback, transition readback to HostRead, submit, wait for that exact submission, and validate every CPU-flat-visible cluster against the GPU command slots. Extra GPU-visible clusters are accepted conservatively; exact GPU/CPU set equality is not required. The CPU hierarchy and flat visible-cluster lists must match exactly before dispatch validation is accepted.
- Return compute/storage/argument buffers to Undefined for safe staged update/reuse on the next frame.

Frame Graph v0.3 remains texture-only. These buffer transitions are explicit RHI commands, not FrameGraph buffer resources.

## 5. Renderer and demo scene

The renderer builds a spatially clustered world-space aggregate mesh whenever the scene revision changes. The demo scene in apps/engine/main.cpp now contains 66 objects: mixed cubes, pyramids, octahedra, tetrahedra, triangular prisms, a broad platform, and two tall pylons. They span multiple depths and include geometry outside the view frustum. The optional extra-cube toggle remains available.

The first implementation is intentionally one aggregate vertex-color material and one indirect draw. It is not yet a general multi-material/multi-mesh batching or virtualized-geometry production path.

## 6. Verification

Hardware: RTX 4060 Laptop GPU, Windows, D3D12 and Vulkan.

- Full Debug build: passed.
- Full Release build: passed.
- Full Debug CTest: 29 registered, 28 enabled passed, 0 failed; one documented Intel Vulkan-iGPU test remains disabled.
- Full Release CTest: same result.
- renderer_gpu_culling_d3d12: passed.
- renderer_gpu_culling_vulkan: passed.
- Stress fixture: 31 clusters; 20 visible and 11 rejected (35.5% of fixed command slots zeroed) under the test frustum.
- GPU command readback was checked for no false negatives against the CPU flat oracle on first frame and after scene-transform rebuild; conservative extra GPU-visible clusters are permitted. The CPU flat and hierarchy visible sets are compared exactly.
- Three-frame test passed: initial readback/oracle, repeated-frame resource-state reuse, then scene-transform change and GPU resource rebuild followed by a second oracle pass.
- Test-window pixel capture: 918 unique RGB colors and 551,361 pixels differing from the sampled background, confirming a non-empty rendered scene.
- Actual demo application pixel capture: 847 unique sampled colors on D3D12 and 935 on Vulkan.

The 35.5% rejected-slot ratio is a culling-correctness/workload observation, not a frame-time speedup. The 2026-11-16 addendum below now records absolute GPU compute/indirect/frame timing and fanout sensitivity; no direct-baseline speedup or VRAM reduction is claimed.

## 7. Current implementation gaps — Black-Mesh remains open

The following are not optional polish tasks. They are required parts of the complete Black-Mesh product vision; see [BLACK_MESH_VISION.md](BLACK_MESH_VISION.md) for the architecture stages and completion gates.

1. **Compacted visible-frontier traversal:** the current level-synchronous path dispatches every node at every depth, even when a parent was rejected. Compact visible-node IDs/frontiers or a hybrid scheduler, with capacity/overflow diagnostics, exact CPU flat/hierarchy oracle agreement, and one-sided GPU no-false-negative validation, remains open.
2. **Visible compaction:** fixed slots still issue clusterCount indirect records; rejected records contain zero work. Append/compaction and GPU count-buffer indirect are not implemented.
3. **FrameGraph buffers:** graph v0.3 remains texture-only. Add typed buffer resources, read/write hazards, transitions, and lifetime planning in a future graph revision.
4. **Multi-material and multi-mesh:** the current renderer aggregates scene geometry into one world-space vertex-color mesh and one pipeline. Material IDs, per-cluster metadata, transforms, and multiple draw groups remain open.
5. **Occlusion:** no depth-pyramid/HZB occlusion; only conservative frustum rejection.
6. **Queues:** compute dispatch uses the graphics queue. Async compute, queue-family ownership, and cross-queue synchronization remain deferred.
7. **Measurement:** CPU reference, GPU hierarchy+leaf compute, CPU indirect-record, GPU indirect-draw, and whole-command-list frame costs are now measured on one regular-grid fixture across fanouts 2/4/8/16. A direct/no-culling baseline, broader spatial/visibility distributions, representative production geometry, and actual allocation/VRAM delta remain open. GPU timestamps are elapsed intervals, not utilization.
8. **Coverage:** D3D12/Vulkan are verified on RTX 4060. Intel Vulkan iGPU test remains disabled due to its documented driver crash; AMD, GTX 1650, and Linux Vulkan verification remain open.

## 8. Wave 10 investigation — multi-dispatch isolation (2026-11-15)

A D3D12 RHI regression test was added to `tests/rhi_d3d12_tests.cpp` to isolate the mechanisms required by a top-down frontier traversal without modifying the verified renderer path. It creates three compute pipelines with different storage layouts: (A) a UAV writer, (B) an SRV reader + distinct UAV writer after a pipeline/root-signature switch, and (C) an in-place read/write UAV increment kernel. The command list records A → B → C → C, with explicit storage transitions/UAV barriers between repeated C dispatches, then copies to a Readback buffer and validates the exact four-word result after waiting on the submission fence.

**D3D12 result:** `rhi_d3d12` passes on the RTX 4060. Readback proves the expected values `{12, 15, 18, 21}`. This establishes that a basic pipeline switch, SRV/UAV rebinding, repeated UAV dispatches, explicit same-native-state UAV barriers, and fenced readback work in isolation. It does not identify the cause of the earlier Wave 10 renderer mismatch; the hierarchy data layout, level scheduling, and per-dispatch parameters remain to be tested independently.

**Vulkan descriptor snapshot bug (fixed):** the backend previously reused one descriptor set per pipeline/frame slot and updated it for each later dispatch. Recorded dispatches could therefore observe the final buffer bindings rather than their own. Vulkan now allocates a fresh descriptor set for every `BindComputePipeline` from a 256-set-per-pipeline/per-frame-slot ring, recycled only after the slot fence completes. D3D12 enforces the same public binding rule: rebind the pipeline before changing storage bindings after a dispatch. A Vulkan regression test records two dispatches through the same pipeline with different output buffers and verifies both exact readbacks (`A=3/1/7/5`, `B=3/1/7/5`). The test passes on the RTX 4060.

**Vulkan shader-ingestion limitation (still open):** a first parallel test using new GLSL kernels was removed because `VulkanDevice::CreateShader` accepts only exact matches for the existing canonical shader strings and returns their precompiled SPIR-V modules; it cannot currently ingest arbitrary GLSL or select additional compute modules. A source-to-SPIR-V build-time registry is required before a second Vulkan compute kernel can be integrated. This is recorded in `docs/BACKEND_OPEN_TASKS.md` §3.5 and the RHI compute proposal §3.4.

The production renderer and Wave 9 shaders were not changed in this investigation. No top-down traversal or GPU performance improvement is claimed.

## 9. Files

- engine/rhi/rhi_types.h
- engine/rhi/rhi_device.h
- engine/rhi/rhi_d3d12.cpp
- engine/rhi/rhi_vulkan.cpp
- engine/renderer.cpp
- engine/renderer.h
- engine/shaders/black_mesh_cull.hlsl
- engine/shaders/black_mesh_cull.comp
- engine/shaders/generated/black_mesh_cull_comp.h
- tests/renderer_gpu_culling_tests.cpp
- tests/rhi_capabilities_tests.cpp
- docs/RHI_CONTRACT.md


## 10. Formal Spike C measurement follow-through (2026-11-16)

### Hardware and verification

- Machine: Lenovo 21N5, Intel Core i9-14900HX, 32 GiB RAM.
- GPU: NVIDIA GeForce RTX 4060 Laptop GPU, 8,188 MiB reported by `nvidia-smi`, driver 596.49. D3D12 and Vulkan benchmarks explicitly select the NVIDIA discrete adapter.
- Full Debug and Release builds passed after CMake reconfiguration, serialized with MSBuild `/m:1`.
- At the formal Spike C run, CTest had 35 registered / 34 enabled tests and all enabled tests passed; `rhi_vulkan_igpu` remained disabled. The later independent audit after recursive spatial-LOD registration initially caught that separate CPU LOD test failing while its code was being updated. After the existing worktree update, the final Debug/Release build and CTest passed all 35 enabled tests (36 registered); `rhi_vulkan_igpu` remains disabled. No recursive spatial-LOD files were changed by this GPU-culling audit.
- `renderer_gpu_culling_d3d12` and `renderer_gpu_culling_vulkan` pass in Debug and Release. They exercise native dispatch, GPU-written indexed-indirect execution, one-sided no-false-negative readback against the CPU flat oracle (with exact CPU hierarchy agreement), repeated-frame transitions, transform rebuild, frustum-edge and near-plane camera cases, and presented pixels.
- CPU culling tests cover degenerate geometry, disconnected clusters, tangent/boundary contact, large finite coordinates, invalid/non-finite planes and bounds, malformed hierarchy spans, and transactional failure. GPU HZB edge cases are not tested because no HZB path exists.

### Release benchmark method

The GPU workload is a 256×256 regular grid (131,072 source triangles, 2,048 clusters), with 240 visible and 1,808 rejected clusters (88.3% rejected). Each backend ran three independent blocks; each fanout has five warmup frames and 15 measured frames per block (45 samples/fanout/backend). Fanout order alternated/rotated between blocks. Reported p50/max values below are computed from all 45 raw measured samples. CPU frame is `Renderer::Render` wall time; CPU indirect record is the time around the RHI `DrawIndexedIndirect` call. GPU compute covers every hierarchy-level dispatch plus leaf culling; GPU indirect is the indexed-indirect execution interval; GPU frame is the whole command-list interval.

| Backend | Fanout | Nodes / levels | Visible / rejected nodes | CPU frame p50/max (ms) | CPU indirect record p50/max (µs) | GPU compute p50/max (µs) | GPU indirect p50/max (µs) | GPU frame p50/max (µs) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| D3D12 | 2 | 2,047 / 11 | 291 / 1,756 | 0.5097 / 6.0332 | 2.2 / 28.3 | 32.768 / 37.888 | 21.504 / 23.552 | 76.800 / 87.040 |
| D3D12 | 4 | 683 / 6 | 111 / 572 | 0.5153 / 10.3056 | 2.1 / 6.9 | 20.480 / 23.552 | 21.504 / 27.648 | 65.536 / 75.776 |
| D3D12 | 8 | 293 / 4 | 49 / 244 | 0.4302 / 5.6970 | 2.1 / 5.5 | 15.360 / 18.432 | 22.528 / 30.720 | 59.392 / 79.872 |
| D3D12 | 16 | 137 / 3 | 29 / 108 | 0.4665 / 5.6633 | 2.1 / 29.4 | 12.288 / 14.336 | 21.504 / 41.984 | 57.344 / 77.824 |
| Vulkan | 2 | 2,047 / 11 | 291 / 1,756 | 0.5695 / 7.4872 | 0.6 / 2.0 | 35.968 / 44.832 | 20.960 / 23.136 | 89.664 / 140.448 |
| Vulkan | 4 | 683 / 6 | 111 / 572 | 0.5284 / 4.3122 | 0.3 / 7.4 | 22.880 / 62.848 | 21.120 / 23.296 | 76.512 / 113.920 |
| Vulkan | 8 | 293 / 4 | 49 / 244 | 0.5915 / 4.5657 | 0.7 / 1.9 | 18.368 / 58.016 | 21.216 / 27.584 | 75.872 / 115.424 |
| Vulkan | 16 | 137 / 3 | 29 / 108 | 0.5512 / 6.6844 | 0.6 / 1.6 | 15.808 / 47.456 | 21.216 / 23.392 | 69.888 / 105.248 |

Fanout 2→16 reduces GPU-compute p50 by 62.5% on D3D12 and 56.1% on Vulkan for this grid; whole-command-list GPU-frame p50 falls 25.3% and 22.1%, respectively. The indirect-draw interval remains roughly 21–22 µs. This is absolute cost/fanout sensitivity only, not a GPU-culling speedup: there is no direct/no-culling baseline, the fixture is a regular grid with high rejection, and every node in every level is still dispatched. CPU frame maxima contain millisecond outliers; they are not GPU timing samples. No VRAM delta was measured.

Raw measured samples are in `docs/benchmarks/2026-11-16-black-mesh-spike-c-gpu-d3d12.txt` and `docs/benchmarks/2026-11-16-black-mesh-spike-c-gpu-vulkan.txt`. The paired CPU reference benchmark (512×512 grid, 524,288 triangles, 16,384 leaves, 23 visible clusters) is in `docs/benchmarks/2026-11-16-black-mesh-spike-c-cpu.txt`. Its fanout-2 hierarchy p50 is 0.0286 ms versus flat p50 0.1699 ms; fanout 16 is 0.0543 ms. CPU and GPU fixtures differ in size and are not compared directly.

### HZB contract — design only

The current `PerspectiveFovRH` maps near depth to 0 and far depth to 1; D3D12/Vulkan depth attachments clear to 1.0 and use LESS. This is forward-Z. A future HZB must max-reduce depth. Reject a candidate only when its nearest projected depth is farther than the maximum HZB depth of every texel overlapped by its conservative projected rectangle plus epsilon. Expand the rectangle by at least one pixel, choose a mip where the rectangle covers no more than 2×2 texels, and sample every covered texel. Clear depth 1.0, invalid samples, screen-boundary uncertainty, non-finite projection, clip-space w ≤ 0, and near-plane intersections fail open (visible). Odd mip levels must max-reduce every valid child texel.

The first implementation should use a same-frame pyramid generated after an opaque depth prepass and before cluster culling. Previous-frame HZB remains out of scope until conservative reprojection and invalidation are proven; camera cuts, projection/FOV changes, viewport resize, depth-convention changes, invalid motion, and disocclusion uncertainty invalidate temporal history. Current RHI compute supports storage-buffer bindings but no sampled-image/texture bindings, and Frame Graph v0.3 is texture-only with no buffer hazards/lifetimes. HZB is therefore deliberately not implemented and has no correctness or performance claim.

See [formal Spike C report](black-mesh-spike-c-culling.md) for the full table, design contract, and remaining tasks.

## 11. 2026-11-16 compacted-frontier implementation update — supersedes the old scheduling gaps

The historical sections above accurately describe the earlier level-synchronous/fixed-slot implementation at the time they were written. They are not the current implementation state. The following committed changes supersede those specific gaps:

- 75788b0 adds per-depth visible frontier buffers on D3D12/Vulkan. A rejected parent does not enqueue its descendants; the next level consumes only the compacted visible node IDs.
- 52a4400 adds a GPU pass that derives indirect dispatch dimensions from the current frontier count. D3D12/Vulkan consume those dimensions through DispatchIndirect.
- 8d3c8c1 adds SupportsIndirectDrawCount and DrawIndexedIndirectCount; D3D12 and Vulkan implement native count-buffer execution.
- The leaf stage compacts visible cluster commands and writes the GPU command count. The renderer uses count-buffer indirect drawing when supported, retaining a fixed-count fallback.
- Capacity checks validate frontier counts and draw-command references. CPU visibility oracles and readback require no false negatives; conservative extra visibility is permitted.
- Focused renderer fixture: 58/100 hierarchy nodes visited, 27 visible nodes, 5 levels; 17/296 clusters submitted; one count-buffer indirect draw. CPU oracle, repeated-frame reuse, scene rebuild and presented-pixel checks pass.
- The renderer-owned CPU continuous-LOD runtime is integrated and tested on D3D12/Vulkan. It selects a camera-dependent frontier with hysteresis and uploads selected geometry only when it changes.

The new black_mesh_gpu_lod library builds a persistent multi-resolution cluster atlas (base clusters plus simplified parent clusters, nodes, roots, child links, coarse cluster IDs, bounds and cumulative error). Its Debug/Release synthetic fixture reports 9 nodes, 1 root, 16 base clusters, 22 parent clusters and 8 links. This builder is not yet uploaded or consumed by GPU LOD traversal. The existing renderer still selects CPU geometry, then applies the compacted GPU visibility path to the selected mesh.

The current full Debug and Release builds pass. Each CTest run registers 39 tests: 38 enabled passed, zero failed, one Intel Vulkan-iGPU test remains disabled. The current verified state and next GPU LOD integration steps are in docs/CURRENT_STATUS.md and docs/NEXT.md.

These updates do not establish HZB, visibility-buffer rasterization/material resolve, streaming/residency, a 10M-triangle result, Nanite parity, end-to-end speedup or VRAM savings.