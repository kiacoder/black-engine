# Black-Mesh RHI Compute + Buffer-Graph Contract Proposal

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

**Date:** 2026-11-15
**Status:** Initial compute/storage/fixed-count indirect subset implemented as RHI v2.1 on D3D12/Vulkan. The remaining buffer-aware Frame Graph, GPU compaction/count-buffer indirect, and broader compute binding design remain proposals.
**Scope:** The smallest honest public RHI/frame-graph extension that can execute Black-Mesh GPU culling and indexed-indirect cluster draws on D3D12 and Vulkan.

> **Status note (2026-11-15 closeout):** this proposal began as a pre-implementation design record. The D3D12/Vulkan top-down hierarchy visibility path and its separate flat/hierarchy/leaf shader modules are now implemented and verified. The remaining proposal sections describe deferred/generalized capabilities; see [the current status ledger](../docs/CURRENT_STATUS.md), [Black-Mesh vision](BLACK_MESH_VISION.md), and [consolidated findings](BLACK_MESH_FINDINGS.md) for the current implementation snapshot.

## 1. Why this proposal exists

Spike C has a conservative CPU hierarchy culler and flat oracle. The RHI v2.1 subset expresses compute pipelines, storage-buffer binding, dispatch, whole-buffer transitions, explicit buffer copies/readback, and fixed-count indexed-indirect draw on D3D12/Vulkan. The verified renderer packs Spike-B nodes root-to-leaf, dispatches hierarchy visibility once per depth, then culls leaves into fixed-slot indirect commands; this avoids per-leaf ancestor walks but is not yet a compacted visible frontier. GPU visible-ID compaction/count-buffer and branch-frontier scheduling remain future algorithm work. Frame Graph v0.3 still owns TextureDesc resources only; its StorageRead/StorageWrite labels do not create a buffer resource or a usable buffer hazard path. The GPU follow-on implementation and verified limits are recorded in black-mesh-spike-d-gpu-driven-culling.md and the November 15 closeout handoff.

Implementing backend-private commands would bypass the public contract and make the renderer non-portable. This proposal therefore puts the missing operations in the shared contract first.

## 2. Design constraints

1. **No fake capability:** unsupported backends return unsupported and do not silently CPU-fallback inside a GPU API call.
2. **D3D12 + Vulkan first:** these are the verified Crown reference backends. Other backends keep their current direct renderer path until they implement the same public operations and tests.
3. **One queue initially:** compute dispatch is recorded on the current graphics command list/queue. Async-compute queues, ownership transfers, and cross-queue scheduling are explicitly out of scope.
4. **Whole-buffer state initially:** no byte-range/subresource state tracking in the first contract revision. Buffer offsets/ranges still apply to descriptor bindings and indirect argument offsets.
5. **Explicit descriptor layout:** compute pipelines declare their storage-buffer binding slots and access intent. Runtime binding must match the declared layout.
6. **GPU completion is fence-proven:** storage/indirect allocations cannot be recycled or overwritten while submitted work may still read them.
7. **CPU oracle remains authoritative:** GPU visible IDs and indirect arguments must match the CPU reference on adversarial fixtures before renderer integration.
8. **No performance promise:** correctness comes first; GPU timings and end-to-end measurements are separate gates.

## 3. Proposed RHI surface

### 3.1 Types

- Add ComputePipelineHandle as a generation-checked typed handle.
- Add ShaderStage::Compute.
- Add BufferState values: Undefined, VertexRead, IndexRead, UniformRead, StorageRead, StorageWrite, StorageReadWrite, IndirectArgument, CopySource, CopyDestination, and HostRead.
- Add MemoryResidency::Readback as a distinct CPU-readable GPU destination allocation; HostVisible remains the existing upload/update path and must not be treated as readback memory.
- Add StorageBufferAccess: ReadOnly, WriteOnly, ReadWrite.
- Define a backend-neutral 20-byte DrawIndexedIndirectArgs record with the five fields shared in layout by D3D12_DRAW_INDEXED_ARGUMENTS and VkDrawIndexedIndirectCommand: indexCountPerInstance, instanceCount, startIndexLocation/firstIndex, baseVertexLocation/vertexOffset, and startInstanceLocation/firstInstance. The signedness of the base-vertex field is preserved.
- Add ComputeStorageBindingDesc { uint32_t binding; StorageBufferAccess access; } and ComputePipelineDesc { ShaderHandle computeShader; const ComputeStorageBindingDesc* storageBindings; uint32_t storageBindingCount; }.

The binding list is copied/consumed during pipeline creation; callers do not need to retain the descriptor array after a successful call. Duplicate binding numbers, null shader handles, invalid stages, and unsupported access/layout combinations fail with LastError().

### 3.2 Pipeline and resource operations

The following is the broader target surface. The fixed-count subset marked “implemented” is normative in RHI v2.1; count-buffer execution and buffer-aware graph methods remain deferred.

Implemented v2.1: SupportsCompute, SupportsStorageBuffers, SupportsIndirectDraw, CreateComputePipeline, BindComputePipeline, BindStorageBuffer, Dispatch, TransitionBuffer, CopyBuffer, ReadBuffer, and DrawIndexedIndirect.

Deferred: SupportsIndirectCount, DrawIndexedIndirectCount, GPU append/visible-ID compaction, async-compute queue operations, and FrameGraph buffer resource/hazard APIs.

Proposed methods:

- ComputePipelineHandle CreateComputePipeline(const ComputePipelineDesc&)
- bool SupportsCompute() const noexcept
- bool SupportsStorageBuffers() const noexcept
- bool SupportsIndirectDraw() const noexcept
- bool SupportsIndirectCount() const noexcept
- bool BindComputePipeline(CommandListHandle, ComputePipelineHandle)
- bool BindStorageBuffer(CommandListHandle, uint32_t binding, BufferHandle, uint64_t offsetBytes, uint64_t sizeBytes)
- bool Dispatch(CommandListHandle, uint32_t groupsX, uint32_t groupsY, uint32_t groupsZ)
- bool TransitionBuffer(CommandListHandle, BufferHandle, BufferState after)
- bool CopyBuffer(CommandListHandle, BufferHandle source, uint64_t sourceOffsetBytes, BufferHandle destination, uint64_t destinationOffsetBytes, uint64_t sizeBytes)
- bool ReadBuffer(BufferHandle, uint64_t offsetBytes, void* destination, uint64_t sizeBytes)
- bool DrawIndexedIndirect(CommandListHandle, BufferHandle args, uint64_t offsetBytes, uint32_t drawCount, uint32_t strideBytes)
- bool DrawIndexedIndirectCount(CommandListHandle, BufferHandle args, uint64_t argsOffsetBytes, BufferHandle count, uint64_t countOffsetBytes, uint32_t maxDrawCount, uint32_t strideBytes)

Compute binding and dispatch are invalid inside a graphics render pass. Dispatch dimensions must be non-zero and within device limits. Binding validates BufferUsage::Storage, access compatibility, offset alignment, non-zero size, and overflow-safe range bounds. Indirect operations validate BufferUsage::IndirectArgs, required alignment, stride, count-buffer usage, and overflow-safe ranges. Calls return false with a diagnostic instead of recording partial commands on invalid input.

DrawIndexedIndirectCount is separately capability-gated; it must not be inferred from support for ordinary indirect draws. If count-buffer execution is unavailable, the caller may use a CPU-known draw count with DrawIndexedIndirect, but must not read a GPU-written count back implicitly.

### 3.3 State and synchronization semantics

TransitionBuffer(command, buffer, after) mirrors the v0.3 texture-state contract: the backend tracks the authoritative current state; callers supply only the desired state. Same-state transitions are no-ops except where a write-after-write dependency is required. Storage writes followed by storage reads/writes, indirect-argument reads, vertex/index reads, or copy operations must produce the native memory dependency required by that backend.

- D3D12 maps states to D3D12_RESOURCE_STATE_* and emits UAV ordering barriers when state alone cannot express the dependency.
- Vulkan maps to buffer access masks and pipeline stages using the backend's supported barrier API; storage-write → storage-read/indirect/vertex dependencies must be explicit. Queue-family ownership transfer is not needed while all work remains on one queue.

CopyBuffer records an explicit GPU copy and validates CopySource/CopyDestination usage, offsets, size, and overflow-safe bounds. ReadBuffer is a host-side copy from a Readback-residency buffer only; it validates non-null destination, non-zero size, and overflow-safe bounds, and returns false while the buffer's last GPU-write submission is incomplete. It never inserts an implicit device-wide wait. Current renderer tests copy GPU-written fixed indirect arguments into Readback buffers, submit, wait on the exact fence, then call ReadBuffer and compare every command with the CPU oracle. Visible-ID/count readback is deferred with compaction/count-buffer support. D3D12 uses a readback heap as the copy destination; Vulkan uses host-visible coherent memory with a transfer-write → host-read dependency. Do not bind a D3D12 readback heap as a compute UAV.

Submit, CompletedValue, WaitForValue, and destruction retain their existing v2.0 semantics. A buffer used by a submitted compute or indirect command remains alive until its last-use submission is complete.

### 3.4 Compute binding layout

The initial layout intentionally supports storage buffers only. Binding numbers are explicit and stable between HLSL (register(tN/uN) as appropriate) and Vulkan GLSL (set=0,binding=N). Backend shader variants must agree with the declared layout. The pipeline owns the native root-signature/descriptor-set layout; per-command-list buffer binding allocates/updates descriptors according to the backend's frame-safe descriptor policy.

**Historical shader-ingestion limitation (initial Wave 10 snapshot):** `VulkanDevice::CreateShader` does not compile arbitrary GLSL at runtime. The closeout now registers exact canonical flat-cull, hierarchy-visibility, and leaf-cull compute sources, each mapped to its own build-time SPIR-V module; unknown source/stage pairs are rejected. This is still not a general shader system. A source-hash/build registry and broader approved-kernel pipeline remain open. D3D12 accepts HLSL through the OS compiler.

**Per-dispatch descriptor snapshot semantics (Wave 10 RHI hardening, verified 2026-11-15):** Vulkan must not rewrite one descriptor set after a dispatch command has been recorded if a later dispatch needs different buffer bindings; all commands referencing that set would observe its final contents at execution. The backend now allocates a fresh set for each `BindComputePipeline` from a 256-set-per-pipeline/per-frame-slot ring and only recycles a slot after its fence completes. D3D12 enforces the same public rule: after `Dispatch`, rebind the pipeline before changing storage bindings. Unchanged bindings may be dispatched repeatedly. A native Vulkan regression records two dispatches with one pipeline and different output buffers, then proves both buffers contain their own expected command. D3D12 multi-pipeline/repeated-UAV readback also passes.

Uniform buffers, sampled images, samplers, bindless indexing, push constants for compute, and general reflection are not part of v2.1. The implemented first kernel uses storage buffers for flat cluster bounds/draw metadata, frustum planes, a cluster-count parameter, and fixed indirect arguments. Hierarchy nodes/children, visible-ID compaction, and indirect count output remain future uses/extensions.

### 3.5 Indirect argument and cluster draw ABI

The RHI binds R32_UINT index buffers while Spike-A emits uint16 cluster-local indices. The implemented first GPU path promotes the flattened cluster index stream to uint32; it never reinterprets uint16 bytes as R32 indices. For each visible cluster, the generated DrawIndexedIndirectArgs uses indexCountPerInstance=cluster.indexCount, instanceCount=1, firstIndex=cluster.indexOffset, vertexOffset=cluster.vertexOffset, and firstInstance=0. firstInstance remains zero because this initial renderer has no per-cluster draw-metadata lookup. Offsets/counts are validated against the promoted GPU buffers before dispatch setup.

A future multi-draw metadata path may consume the system instance index (SV_InstanceID / gl_InstanceIndex) as the index into a parallel per-draw metadata buffer; it cannot depend on the current 64-byte per-draw push-constant path, because indirect multi-draw does not issue a separate push-constant update per command. That metadata path is not used in v2.1: the implemented fixed-slot commands set firstInstance=0 and all clusters share one world-space aggregate mesh/material. Vulkan shader-draw-parameters/firstInstance behavior and D3D12 StartInstanceLocation must be verified before a future metadata-driven variant is enabled.

The five-field argument record is 20 bytes. D3D12 ExecuteIndirect and Vulkan vkCmdDrawIndexedIndirect accept a caller-specified stride; validate API alignment and stride constraints independently. GPU-generated count is a uint32 value. Count-buffer execution remains a separate capability from fixed-count indirect drawing.

## 4. Proposed frame-graph v0.4 buffer resources

### 4.1 Resource declaration

Generalize a graph resource to an explicit kind: Texture or Buffer, with the matching TextureDesc or BufferDesc. The executor receives separate typed texture and buffer handle arrays (or a single tagged resource map); it must never reinterpret a buffer handle as a texture handle.

Add buffer usages at minimum:

- StorageRead
- StorageWrite
- StorageReadWrite
- IndirectArgumentRead
- VertexRead
- IndexRead
- CopySource
- CopyDestination

The current texture-only storage labels should become texture-specific storage usages or be validated strictly against resource kind. Invalid kind/usage pairs are compile errors.

### 4.2 Hazards and transitions

Whole-buffer hazards use the existing declaration-order rules: reads depend on the latest writer; writes depend on the latest writer and all readers since that writer. A pass may declare a buffer once in v0.4; read-write is an explicit single usage rather than two duplicate declarations. The compiler emits buffer transition records separately from texture transitions.

The executor calls TransitionBuffer before the pass body, just as it currently calls TransitionTexture. First-use reads of transient buffers fail compilation. Imported buffers must declare their initial state/usage. No buffer alias-slot planning is included in v0.4; physical buffer heaps/aliasing need their own requirements and correctness proof.

### 4.3 Pass execution

Pass bodies remain renderer-owned. A compute pass binds a compute pipeline and declared storage buffers, dispatches, then the graph executor transitions output buffers for subsequent indirect/vertex/index reads. The first implementation uses the existing graphics queue and one command list; async compute and multi-queue ownership remain out of scope.

## 5. Black-Mesh first GPU slice after approval

1. Upload immutable Spike-A clusters and Spike-B hierarchy into device-local storage buffers.
2. Upload six frustum planes and any camera constants through the existing explicit upload/update path.
3. Dispatch one conservative hierarchy-culling compute kernel. A node may be rejected only using the same support-vertex test and outward uncertainty margin as the CPU reference; uncertain/tangent cases remain visible.
4. Emit visible source-cluster IDs and GPU draw arguments/count. Use a bounded output capacity and explicit overflow flag; overflow must fail the frame/test rather than silently drop visible geometry.
5. Transition output to indirect-argument and required vertex/index states.
6. Execute indexed-indirect draws on the same graphics queue.
7. Read back IDs/arguments in tests and compare against the CPU flat oracle, including all adversarial cases. Separately pixel-verify rendered output.
8. Measure CPU traversal, GPU dispatch, indirect submission, and full frame independently with native timestamps and paired runs.

Depth-pyramid occlusion is deliberately later. Its depth convention, reduction rule, conservative mip/footprint selection, near-plane behavior, and camera-cut/history invalidation require a separate contract and test design before implementation.

## 6. Backend implementation order

1. Contract review and explicit approval of public API growth.
2. CPU contract tests and default unsupported implementations on every backend.
3. D3D12 compute pipeline, descriptor binding, dispatch, buffer transitions, and indirect draw/count.
4. Vulkan compute pipeline, descriptor sets, dispatch, buffer barriers, and indirect draw/count.
5. Native tests for invalid descriptors/ranges/states, in-flight lifetime, GPU/CPU oracle equality, output overflow, and real indirect execution.
6. Frame-graph buffer resource compiler/executor tests, then renderer integration.
7. Revisit D3D11, GL 4.3+, and WebGPU only as separate backend deliverables; do not raise a capability claim until the complete usable path is implemented and verified.

## 7. Open decisions for the Contract Owner

- Approve or reject the public RHI surface growth in §3.
- Approve the initial storage-buffer-only binding layout, or require a general descriptor-set abstraction now.
- Approve whole-buffer state tracking and no buffer aliasing for the first frame-graph revision.
- Decide whether indexed-indirect count is required in the first GPU slice or may follow ordinary indexed-indirect after a fixed-count correctness pass.
- Confirm that D3D12/Vulkan are the only first-wave implementations, with every other backend refusing honestly.

**No normative contract, implementation, or capability-tier claim is changed by this proposal.**

## 7. Wave 10 implementation follow-up (2026-11-15)

The initial v2.1 subset is implemented, and the Wave 10 RHI regression work tightened its multi-dispatch binding contract:

- D3D12 and Vulkan share the rule that callers must rebind the compute pipeline before changing storage-buffer bindings after a dispatch. This prevents backend-specific descriptor/root-binding behavior from becoming an accidental portability difference.
- Vulkan allocates a fresh descriptor-set snapshot for each compute-pipeline bind from a 256-set-per-pipeline/per-frame-slot ring. A frame-slot cursor is reset only after that slot's submission fence has completed. Exhaustion fails with a diagnostic rather than overwriting a recorded or in-flight descriptor set.
- The D3D12 regression test covers compute pipeline/root-signature switching, SRV-to-UAV flow, repeated in-place UAV dispatch with explicit ordering, and fenced readback of the exact expected values {12, 15, 18, 21}.
- The Vulkan regression test records two dispatches through one pipeline with different output buffers and verifies both readbacks independently. It catches the prior descriptor-set mutation bug where earlier recorded dispatches could observe later descriptor contents.
- Vulkan now registers exact canonical flat-cull, hierarchy-visibility, and leaf-cull sources with separate generated SPIR-V modules. A general source/hash-to-SPIR-V registry remains open; this no longer blocks the verified top-down renderer path.

These changes harden RHI correctness. The subsequent November 15 closeout also implemented and verified level-synchronous top-down hierarchy visibility on D3D12/Vulkan; visible-frontier compaction/count-buffer, a general shader registry, and the complete Black-Mesh renderer remain open. See [the current status ledger](../docs/CURRENT_STATUS.md) and [active backlog](../docs/BACKEND_OPEN_TASKS.md).


## 2026-11-16 v2.2 implementation closeout

The RHI-level GPU-generated indirect compute-dispatch path is now implemented on D3D12 and Vulkan. The public interface exposes SupportsIndirectDispatch and DispatchIndirect; the argument ABI is a 12-byte record containing three uint32 group dimensions. An argument buffer must carry IndirectArgs usage, be in IndirectArgument state, and provide an aligned in-range record.

Both backends require a current, fresh compute-pipeline binding snapshot and all declared storage bindings before dispatch. The snapshot is consumed by the dispatch. Vulkan binds the immutable descriptor-set snapshot immediately before vkCmdDispatchIndirect; D3D12 records ExecuteIndirect using the native dispatch command signature. Invalid/stale pipeline state is rejected as an error rather than passed to the driver.

The regression test uses a registered canonical Black-Mesh compute shader. A first GPU dispatch writes {3,1,7} dimensions into a DeviceLocal indirect-argument buffer; a second dispatch consumes those dimensions indirectly and the output is copied to readback for validation. This verifies GPU-produced arguments rather than a CPU-authored constant and respects Vulkan build-time SPIR-V module registration.

Fresh Debug and Release full builds and CTest runs pass on the RTX 4060 reference workstation: 37 registered, 36 enabled passed, zero failed, one documented Intel Vulkan-iGPU test disabled in each configuration.

**Still deferred:** Frame Graph v0.3 is texture-only. Typed buffer resources, buffer hazards/lifetimes, buffer aliasing, graph-owned compute pass scheduling, and count-buffer draw remain separate Frame Graph v0.4 / future RHI work. Do not describe those as delivered by this RHI increment.
