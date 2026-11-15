# Handoff — 2026-11-15 Wave 8: Black-Mesh GPU Spike D

**Repository:** C:\Users\kiacoder\black-engine
**Branch / HEAD:** main / 43a8499e1496066aaeccb18a9d4183acc12d31f7
**Status:** Initial GPU-driven cluster culling + fixed-count indexed-indirect rendering implemented and verified on D3D12/Vulkan.
**Working-tree policy:** No reset, clean, checkout, stash, commit, or push was performed. All pre-existing modified/untracked work remains in place.

## 1. Executive result

The engine now executes actual GPU-driven Black-Mesh cluster frustum culling and indexed-indirect rendering on both D3D12 and Vulkan.

- Native compute pipelines and storage-buffer binding are implemented in the RHI.
- GPU dispatch tests one cluster AABB per invocation against six frustum planes.
- The GPU writes one 20-byte indexed-indirect command per cluster.
- Rejected clusters write zero index and instance counts.
- The renderer submits the resulting buffer through one indexed-indirect draw.
- First frame after creation/rebuild copies the GPU arguments to Readback memory and compares every cluster command with the CPU flat oracle.
- The renderer's sample scene is now 66 mixed-shape objects rather than two cubes.
- Both backends pass GPU argument/oracle, repeated-frame, transform-rebuild, and visible-window pixel checks.

Naming clarification: the working campaign was called “GPU Spike D”. In formal MASTER_PLAN numbering, GPU cluster culling is Phase 1.1 Spike C. Formal Spike D remains visibility-buffer/deferred-material resolve.

## 2. RHI v2.1

Added shared types and commands:

- ComputePipelineHandle and ShaderStage::Compute.
- StorageBufferAccess, ComputeStorageBindingDesc, ComputePipelineDesc.
- MemoryResidency::Readback and whole-buffer BufferState.
- DrawIndexedIndirectArgs, statically asserted to 20 bytes.
- SupportsCompute, SupportsStorageBuffers, SupportsIndirectDraw.
- CreateComputePipeline, BindComputePipeline, BindStorageBuffer, Dispatch.
- TransitionBuffer, CopyBuffer, ReadBuffer, DrawIndexedIndirect.
- DeviceLocal initial-data staging and DeviceLocal+CopyDestination UpdateBuffer while state is Undefined.

D3D12:
- Compute root signature with SRV/UAV root descriptors.
- UAV-capable DeviceLocal storage resources.
- Native resource/UAV barriers.
- 20-byte indexed-draw command signature and ExecuteIndirect.
- D3D12 readback heap.
- Dispatch refuses to run until every declared storage binding has been populated.

Vulkan:
- Descriptor-set layouts/pools and per-frame descriptor sets.
- Native compute pipeline and vkCmdDispatch.
- VkBufferMemoryBarrier access/stage transitions.
- vkCmdDrawIndexedIndirect.
- Host-visible coherent readback after transfer-to-host dependency.
- Dispatch refuses to run until every declared storage binding has been populated.

Unsupported backends refuse the compute/storage/indirect RHI path. D3D11/OpenGL and other existing render paths remain available. BLACK_ENGINE_GPU_CULLING=0 explicitly disables the GPU path for legacy renderer tests.

## 3. Renderer and scene

- The renderer aggregates current scene geometry into a world-space mesh whenever Scene::Revision changes.
- Existing deterministic cluster builder is used with 64 triangles per cluster and spatial sorting.
- Cluster-local uint16 indices are promoted to uint32 because the RHI index buffer is R32_UINT.
- One aggregate vertex-color mesh is submitted through one indexed-indirect draw.
- The sample scene now contains 63 mixed cubes/pyramids/octahedra/tetrahedra/triangular prisms plus a broad platform and two pylons (66 objects total).
- Geometry spans multiple depths and includes objects outside the view frustum.
- The optional extra-cube toggle remains available.

The initial path is intentionally a single aggregate material/pipeline. It is not yet a generic multi-material/multi-mesh renderer or a virtualized-geometry system.

## 4. GPU command ABI and synchronization

Cluster input is 48 bytes:
- vec4 boundsMin
- vec4 boundsMax
- uvec4 draw: indexCount, firstIndex, vertexOffset, reserved

Other resources:
- Six vec4 frustum planes: 96 bytes.
- One uint32 cluster count.
- One 20-byte indexed-indirect record per cluster.
- Readback size = clusterCount × 20 bytes.

The compute workgroup size is 64. One invocation handles one cluster. The AABB positive support vertex is tested against each plane. A rejected cluster writes indexCountPerInstance=0 and instanceCount=0. firstInstance is zero; this initial path has no per-cluster draw metadata lookup.

Per-frame order:
1. Update the DeviceLocal frustum buffer while it is in Undefined state (staged copy).
2. Transition cluster/frustum/params to StorageRead and arguments to StorageWrite.
3. Bind compute pipeline/storage buffers and dispatch.
4. Transition arguments to IndirectArgument.
5. Render through DrawIndexedIndirect.
6. On first frame/rebuild only, transition arguments to CopySource, copy to Readback, transition readback to HostRead, submit and wait for the exact write fence, then compare against CPU oracle.
7. Return compute/storage/argument buffers to Undefined for safe reuse/update.

Frame Graph v0.3 is still texture-only. These buffer transitions are explicit RHI calls, not FrameGraph buffer resources.

## 5. Verification

Hardware: RTX 4060 Laptop GPU, Windows.

| Check | Result |
|---|---|
| Full Debug build | PASS |
| Full Release build | PASS |
| Debug CTest | 29 registered; 28 enabled passed; 0 failed; 1 disabled |
| Release CTest | 29 registered; 28 enabled passed; 0 failed; 1 disabled |
| renderer_gpu_culling_d3d12 | PASS |
| renderer_gpu_culling_vulkan | PASS |
| Stress fixture | 31 clusters; 20 visible, 11 rejected (35.5%) |
| GPU argument readback vs CPU flat oracle | Exact match |
| Repeated frame / resource-state reuse | PASS |
| Scene transform change / GPU resource rebuild / second oracle | PASS |
| Test-window pixel capture | 918 unique RGB colors; 551,361 pixels differed from sampled background |
| Actual demo app D3D12 pixel capture | 847 unique sampled colors |
| Actual demo app Vulkan pixel capture | 935 unique sampled colors |

The 35.5% rejected-slot ratio is a culling workload/correctness observation, not a frame-time speedup. GPU compute-only duration and actual VRAM delta have not yet been measured; no performance or memory-saving claim is made.

The disabled test is rhi_vulkan_igpu, retained due to the documented Intel Vulkan driver crash. D3D12/Vulkan GPU execution was verified on the RTX 4060 Laptop GPU.

Release build emitted existing warnings in D3D9 unused/conversion parameters, main.cpp _wgetenv usage, and benchmark getenv usage. Build completed successfully; no new compute-path compile errors remained.

## 6. Tests and project integration

- Added tests/renderer_gpu_culling_tests.cpp.
- Added CTest targets renderer_gpu_culling_d3d12 and renderer_gpu_culling_vulkan.
- Existing renderer_scene tests set BLACK_ENGINE_GPU_CULLING=0 so their CPU/instancing-specific assertions remain meaningful; the new GPU tests exercise the enabled path.
- Added RHI v2.1 compile-time API/ABI locks to tests/rhi_capabilities_tests.cpp.
- black_renderer now links black_mesh_clusters and black_mesh_culling.
- HLSL and GLSL compute shaders are mirrored in renderer sources and backend-compiled shader artifacts.
- RHI_CONTRACT.md is now v2.1.
- CURRENT_STATUS.md and BACKEND_OPEN_TASKS.md point to this Wave 8 handoff.
- MASTER_PLAN.md marks formal Phase 1.1 Spike C's initial flat GPU path complete.

## 7. Remaining work (do not claim complete)

1. GPU traversal of the Spike-B hierarchy; current kernel scans flat clusters.
2. Visible-ID compaction/append and indirect count-buffer execution; current path uses fixed command slots.
3. FrameGraph v0.4 buffer resources, read/write hazards, transitions, and lifetime planning.
4. Depth-pyramid/HZB occlusion.
5. Multi-material/multi-mesh grouping, per-cluster metadata, and transform/material indirection.
6. Async compute, queue-family ownership, and cross-queue synchronization.
7. GPU compute-only timing and actual GPU allocation/VRAM measurement.
8. AMD/GTX 1650/Linux Vulkan coverage and Intel Vulkan iGPU investigation.
9. Formal Master Plan Spike D: visibility buffer and deferred material resolve.

See research/black-mesh-spike-d-gpu-driven-culling.md for the detailed technical report and research/black-mesh-rhi-compute-contract-proposal.md for the deferred contract scope.

## 8. Repository integrity

- HEAD remains 43a8499e1496066aaeccb18a9d4183acc12d31f7.
- Existing uncommitted work from prior waves remains untouched.
- git diff --check passed; Git printed only line-ending normalization warnings for existing mixed LF/CRLF files.
- No commit or push was created.
