# Black-Mesh GPU Spike D — GPU hierarchy culling and indexed-indirect rendering

> **Product context:** This is one verified foundation milestone toward [Black-Mesh](BLACK_MESH_VISION.md), Black Engine's Nanite-equivalent virtualized geometry crown system. It is not the product definition or the completion of Black-Mesh. The full subsystem includes GPU-driven visibility, visibility-buffer rasterization/material resolve, continuous LOD, occlusion, virtualized streaming/residency, production asset integration, tools, and measured end-to-end performance.
>
> **Status supersession (2026-11-15 closeout):** the original per-leaf ancestor-chain implementation and Wave 10 investigation described in the historical sections below were superseded by the verified level-synchronous top-down hierarchy path. See [the closeout handoff](../docs/HANDOFF-2026-11-15-closeout.md) for the authoritative current state and verification.

**Date:** 2026-11-15
**Status:** Implemented and hardware-verified on D3D12 and Vulkan (RTX 4060 Laptop GPU).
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
8. GPU command readback is compared against the CPU flat oracle, and the CPU hierarchy oracle must agree. Integration tests also cover repeated-frame resource-state reuse, scene-transform rebuild, and presented pixels.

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
- One invocation owns one cluster ID; IDs beyond clusterCount return.
- The renderer uploads the Spike-B node AABBs plus a parent-node index for every node and leaf. Each invocation walks that leaf's parent chain toward the root, rejecting as soon as any ancestor AABB is outside the frustum; it then tests the leaf AABB itself.
- For each of six planes, choose the AABB positive support vertex from the plane normal.
- If an ancestor or leaf is outside any plane, write a zero-index/zero-instance command; otherwise write the cluster's indexed draw arguments.
- This is genuine GPU traversal of the hierarchy, but it is a simple per-leaf ancestor walk: shared ancestors may be retested by many invocations. A top-down node-frontier traversal with branch-level parallel rejection and work-efficient scheduling remains future optimization.
- Fixed command count is the CPU-known cluster count. No GPU append buffer, visible-ID compaction, indirect count buffer, or DrawIndexedIndirectCount is used.

Per frame:
- Update the DeviceLocal frustum buffer through the staging path while its state is Undefined.
- Transition cluster/hierarchy/frustum/params to StorageRead and arguments to StorageWrite.
- Bind the compute pipeline and five storage buffers, dispatch, then transition arguments to IndirectArgument.
- Render the complete aggregate mesh with one indexed-indirect call.
- On first frame/rebuild only: transition arguments to CopySource, copy to Readback, transition readback to HostRead, submit, wait for that exact submission, and compare against both CPU flat and CPU hierarchy oracles. The CPU hierarchy and flat visible-cluster lists must also match before dispatch validation is accepted.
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
- GPU command readback matched the CPU flat oracle cluster-by-cluster on first frame and after scene-transform rebuild.
- Three-frame test passed: initial readback/oracle, repeated-frame resource-state reuse, then scene-transform change and GPU resource rebuild followed by a second oracle pass.
- Test-window pixel capture: 918 unique RGB colors and 551,361 pixels differing from the sampled background, confirming a non-empty rendered scene.
- Actual demo application pixel capture: 847 unique sampled colors on D3D12 and 935 on Vulkan.

The 35.5% rejected-slot ratio is a culling-correctness/workload observation, not a frame-time speedup. GPU compute duration and VRAM delta for this new path have not yet been measured; no performance or memory-saving claim is made.

## 7. Current implementation gaps — Black-Mesh remains open

The following are not optional polish tasks. They are required parts of the complete Black-Mesh product vision; see [BLACK_MESH_VISION.md](BLACK_MESH_VISION.md) for the architecture stages and completion gates.

1. **Work-efficient top-down hierarchy traversal:** GPU leaf invocations now walk their uploaded parent-node chain and reject on conservative ancestor bounds. Shared ancestors can be retested by multiple leaf invocations; a top-down node-frontier traversal that rejects whole branches once remains open.
2. **Visible compaction:** fixed slots still issue clusterCount indirect records; rejected records contain zero work. Append/compaction and GPU count-buffer indirect are not implemented.
3. **FrameGraph buffers:** graph v0.3 remains texture-only. Add typed buffer resources, read/write hazards, transitions, and lifetime planning in a future graph revision.
4. **Multi-material and multi-mesh:** the current renderer aggregates scene geometry into one world-space vertex-color mesh and one pipeline. Material IDs, per-cluster metadata, transforms, and multiple draw groups remain open.
5. **Occlusion:** no depth-pyramid/HZB occlusion; only conservative frustum rejection.
6. **Queues:** compute dispatch uses the graphics queue. Async compute, queue-family ownership, and cross-queue synchronization remain deferred.
7. **Measurement:** add GPU compute-only timestamps and compare CPU/GPU frame cost; measure actual allocation/VRAM impact separately. Current app GPU-utilization counters may be unavailable.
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
