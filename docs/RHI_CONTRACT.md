# BLACK ENGINE — RHI CONTRACT
> **Status:** v2.3 — 2026-11-16 (changelog §12) · Contracts are the engine; subsystems are plug-ins to them.
> Current implementation summary: native backends include D3D12, D3D11, D3D9, Vulkan, and OpenGL; browser/WASM backends include WebGL 2, WebGL 1, and WebGPU. OpenGL ES remains unmigrated. D3D12/Vulkan implement compute/storage, direct and GPU-generated indirect dispatch, fixed-count indexed-indirect drawing, and GPU count-buffer indexed-indirect drawing; other backends refuse those RHI paths. Backend tier claims are API capability mappings; complete engine-path support is queried separately. Verification coverage and known exceptions are tracked in [`CURRENT_STATUS.md`](CURRENT_STATUS.md) and [`BACKEND_OPEN_TASKS.md`](BACKEND_OPEN_TASKS.md). Latest full Debug/Release CTest snapshot (2026-11-16): 39 registered, 38 enabled passed; the documented Intel Vulkan-iGPU test remains disabled.

---

## 1. PURPOSE

The RHI (Render Hardware Interface) is the single backend-agnostic contract between Black Engine's renderer and every graphics API family. Its purpose is to make the Director's deployment floor — *"everything: Direct3D, Vulkan, OpenGL, OpenGL ES, WebGPU, all versions"* — achievable without diluting any backend's correctness.

Design stance: **the contract is data-first.** Capabilities are a registry, not a runtime negotiation. A backend never "self-reports" features; it implements a tier, and the tier's meaning is fixed here and tested in `rhi_capabilities_tests.cpp`.

## 2. NON-GOALS

- ❌ A lowest-common-denominator API: the contract exposes tiers honestly; modern backends are never constrained by the ancient tier.
- ❌ Speculative abstraction: no virtual method exists without a concrete consumer in the engine today. (Rule enforced by the Contract Owner.)
- ❌ Hiding the platform: backends may use every platform capability (Article Zero boundary), they just speak this contract outward.

## 3. API FAMILIES AND DEPLOYMENT PRIORITY

Director directive 2026-11-13. Metal dropped by the same directive.

| Priority | Family | Purpose | Highest tier |
|:---:|:---|:---|:---:|
| 1 | **Direct3D** | Windows (founding backend) | Crown (12) |
| 2 | **Vulkan** | Windows, Linux, Android | Crown (1.2+) |
| 3 | **OpenGL** | Older desktop hardware | Advanced (4.3+) |
| 4 | **OpenGL ES** | Older mobile hardware | Advanced (3.2) |
| 5 | **WebGPU** | Browser deployment | Modern |
| 6 | **WebGL** | Browser deployment (legacy) | Classic (2.0), Minimal (1.0) |

## 4. CAPABILITY TIERS (normative)

| Tier | Name | Features (cumulative) | Realized by |
|:---:|:---|:---|:---|
| 1 | Minimal | indexed triangles, present | D3D9, WebGL 1.0; GLES 2.0/GL ≤1.x are target mappings, not implemented backends |
| 2 | Classic | + instancing, multiple render targets | D3D10-class via D3D11 FL 10_x, GL 2.1–3.0; WebGL 2.0 has browser-specific restrictions |
| 3 | Modern | + compute shaders, offscreen render chains | D3D11.0, GL 3.1–4.2, WebGPU; GLES 3.0/3.1 target mapping |
| 4 | Advanced | + indirect draw, async compute, timeline fences | D3D11.1+, GL 4.3+; GLES 3.2 target mapping |
| 5 | Crown | + bindless resources, virtual/sparse memory | D3D12, Vulkan 1.2+ |

**Crown features are the prerequisite set for Black-Mesh (BM) and full Black-Horizon (BH).** Tier ≤ 4 backends run the engine with honestly reduced rendering paths (classic cascaded LODs, probe-based GI) — they never fake the crown systems. Version→tier mapping is normative in `engine/rhi/rhi_capabilities.cpp` and locked by tests.

## 5. RESOURCE MODEL

- **Handles are generation-checked** (`rhi::Handle`): a stale handle can never address a reused slot — same discipline as `black::Scene`.
- **Creation validates or fails.** Every create call returns a null handle plus a diagnostic string on failure. Backends never assert, never show dialogs (errors are data for `BlackEngine_Diagnose` and the MCP server).
- **Destruction is required to respect in-flight GPU use; implementation mechanism varies by backend.** D3D12/Vulkan use fence-tagged retirement for supported resources. Immediate-mode, CPU-backed, and browser paths may use different documented completion/lifetime mechanisms; do not infer a native timeline fence or deferred-retirement implementation solely from a tier label.
- **Memory residency** is explicit: `DeviceLocal` (default), `HostVisible` (CPU upload/update), `Readback` (GPU copy destination, CPU-readable only after its write fence completes), and `Sparse` (Tier 5 virtual paging; not implemented by this Spike-D path).
- **Updateable buffers (v1.8/v2.1):** `BufferDesc::persistentMap` remains valid only with `HostVisible` residency. `IDevice::UpdateBuffer` also accepts D3D12/Vulkan `DeviceLocal + CopyDestination` buffers while their whole-buffer state is `Undefined`; the backend stages the bytes and records the copy at the next `BeginCommandList`. It refuses an in-use or differently-stated buffer. Range validation is overflow-safe. Update calls do not synchronize with submitted GPU work; callers must fence-protect reused storage.
- **Update mechanism is backend-specific:** D3D12/Vulkan retain mappings for HostVisible buffers and use upload staging for DeviceLocal CopyDestination updates; D3D11 uses dynamic map/unmap; OpenGL uses its buffer-update API.
- **Compute/storage/indirect buffers (v2.1–v2.2):** D3D12 and Vulkan expose generation-checked compute pipelines, declared storage-buffer bindings, dispatch, whole-buffer state transitions, explicit GPU buffer copies, fence-checked readback, fixed-count indexed-indirect draw, and GPU count-buffer indexed-indirect draw. D3D12 storage buffers use UAV-capable DeviceLocal resources; Vulkan uses DeviceLocal storage-capable slab ranges. Readback uses a D3D12 readback heap or Vulkan host-visible coherent memory. Unsupported backends return false/null; no hidden CPU fallback is performed inside an RHI call. `BindComputePipeline` starts a fresh storage-binding snapshot; after `Dispatch`, callers must bind the pipeline again before changing storage bindings, while unchanged bindings may be dispatched repeatedly. Vulkan allocates an immutable descriptor-set snapshot per pipeline bind from a 256-set-per-pipeline/per-frame-slot ring, recycled only after that slot's fence completes. GPU-generated indirect compute dispatch (v2.2) additionally requires IndirectArgs usage, IndirectArgument state, an aligned in-range DispatchIndirectArgs record, a fresh pipeline binding snapshot, and every declared storage binding. The dispatch consumes that binding snapshot. Vulkan binds the immutable descriptor set immediately before vkCmdDispatchIndirect; D3D12 records the native ExecuteIndirect dispatch command.
- **Formats validate per backend.** A backend that cannot represent a requested format rejects the request; it never silently substitutes.
- **Texture memory requirements (v1.9):** GetTextureMemoryRequirements reports driver/API allocation size and alignment; Vulkan additionally reports the compatible memory-type mask and dedicated-allocation requirement through VkMemoryDedicatedRequirements. A backend without a native query returns unsupported. These values are not process-wide VRAM usage.
- **Physical transient heaps (v2.0):** TextureHeapDesc describes shared native backing. CreateTextureHeap allocates it; CreatePlacedTexture binds a distinct image/resource at a caller-validated offset; AliasingBarrier records the native memory/resource handoff between non-overlapping occupants. D3D12 uses ID3D12Heap/CreatePlacedResource/D3D12_RESOURCE_BARRIER_TYPE_ALIASING. Vulkan uses alias-capable VkImage objects bound to shared VkDeviceMemory plus an explicit memory dependency. Dedicated-only images, incompatible memory types, misaligned offsets, and out-of-range allocations are rejected. Destroying a heap with live placed textures is refused; callers destroy occupants first, and backend retirement keeps their native objects alive through the last submitted fence.

## 6. SYNCHRONIZATION MODEL

- Every device exposes a **monotonically increasing submission value**: `Submit()` returns the value assigned to that submission. `CompletedValue()` reports only known completed work; a backend without a completion query may conservatively return 0. Callers may host-wait via `WaitForValue()` only when `SupportsCompletionWait()` is true.
- Fence semantics are normative; the current mechanism is backend-specific and is not uniformly implemented as native timeline synchronization. Some lower-tier/browser backends use emulation or immediate-mode completion paths; consult each backend implementation and the current status ledger. Do not assume non-blocking scene-update behavior is identical on every backend.
- **Host completion capability (v1.8):** SupportsCompletionWait is true only when WaitForValue(fence) proves submitted GPU work has completed. A flush, synthetic submission counter, Present call, or CPU-side enqueue acknowledgement is not sufficient. A backend without a completion query must not return its submission counter from CompletedValue; it returns only its last known completion (0 when none is observable). Renderer code that reuses mapped instance storage across frames must require this capability before writing into a reused ring slot.
- **Queue-ordered Signal (v2.0):** Signal returns a nonzero serial only after a native queue operation ordered after all earlier submissions has been successfully enqueued. D3D12 uses ID3D12CommandQueue::Signal; Vulkan submits an empty VkSubmitInfo with a native fence. The serial participates in the same monotonic completion domain as Submit. WaitForValue(0) and unknown/future serials are rejected; they must never report success or wait indefinitely. Vulkan retains native signal fences until completion is proven, and CompletedValue advances only from actual completed queue fences.
- **GPU timestamps (v2.0):** SupportsGpuTimestamps advertises native query availability. BeginGpuTimestamp/EndGpuTimestamp record a pair on the current command list; LastGpuTimeNanoseconds is non-blocking and returns the latest completed pair, while LastGpuTimestampSerial identifies that completed submission. D3D12 uses timestamp query heaps plus ResolveQueryData/readback; Vulkan uses per-frame timestamp query pools and timestampPeriod conversion. This measures GPU elapsed time for the recorded command-list interval, not GPU utilization or total application frame time.
- **GPU buffer synchronization (v2.1–v2.2):** `TransitionBuffer` tracks one state per whole buffer. Storage-write → storage-read/indirect/copy dependencies map to native D3D12 resource/UAV barriers or Vulkan buffer memory barriers with explicit access masks and pipeline stages. `ReadBuffer` accepts only Readback residency in HostRead state after the exact last-write submission completes; it never waits implicitly. `CopyBuffer` requires CopySource/CopyDestination usage and matching states.
- Swap chain: one swap chain per device in v1 (current engine scope); the frame-graph contract generalizes presentation later without breaking device code.

## 7. COMMAND ENCODING

- Tier 3+ records into native command lists. Tier 1–2 backends implement the same `IDevice` interface over immediate-mode calls and report their emulation tier honestly. The engine's draw loop (record → submit → present → signal) is identical on every tier; only the encoder's internals differ.
- **Instance-stream capability (v1.8):** `SupportsInstanceStream()` is true only when `BindInstanceBuffer` plus `DrawIndexedInstanced` consume the instance stream with correct `firstInstance` offsets across multiple mesh runs. A tier's `Feature::Instancing` declaration alone is not proof that the backend implements this engine path. The renderer enables its update ring only when instancing, instance streams, buffer updates, and a real completion wait are all supported.
- **GPU timestamp capability (v2.0):** Timestamp methods default to unsupported. Only backends with a native query implementation return true; the current implementation is D3D12 and Vulkan. Browser and legacy backends retain their direct paths and do not fabricate GPU timing.
- **Compute and indirect encoding (v2.1–v2.3):** `SupportsCompute`, `SupportsStorageBuffers`, and `SupportsIndirectDraw` and SupportsIndirectDispatch describe complete engine RHI paths, not merely API-level shader support. The current implementation is D3D12/Vulkan only. Compute dispatch is recorded on the current graphics queue and is forbidden inside a graphics render pass. Pipelines declare storage binding numbers/access; runtime ranges must match those declarations and satisfy backend alignment. `BindComputePipeline` starts a fresh binding snapshot; after a dispatch, bind the pipeline again before modifying any storage binding. Unchanged bindings may be dispatched again without rebinding. DispatchIndirect consumes the current binding snapshot and requires a DispatchIndirectArgs record in a valid IndirectArgument buffer state. Vulkan binds the immutable descriptor-set snapshot immediately before the indirect command. Vulkan's descriptor-set ring is bounded at 256 pipeline binds per pipeline per frame slot; exhaustion returns a diagnostic rather than overwriting a descriptor set referenced by recorded work. DrawIndexedIndirect remains the fixed-count path. SupportsIndirectDrawCount and DrawIndexedIndirectCount expose GPU-generated command-count submission when the backend has the native entry point. D3D12 uses ExecuteIndirect with a count buffer; Vulkan uses vkCmdDrawIndexedIndirectCount. Both validate argument/count buffer states, ranges, alignment, maximum count and command stride. A fixed-count fallback remains available. Async compute and queue ownership transfer are not exposed.

## 8. FRAME GRAPH (data, not code — per the Master Plan)

Passes declare resource usage (reads/writes); the compiler derives dependencies, stable order, abstract transitions, inclusive lifetimes, and alias slots. v0.3 adds FrameGraphExecution: a generic compiled-pass scheduler that applies resource transitions and alias handoffs in compiled order while the renderer supplies each pass body. Frame Graph v0.3 remains texture-only: formal Spike C records compute/storage-buffer transitions and indirect commands directly through the RHI; buffer resources/hazards are not yet part of the graph compiler. D3D12 transitions map to resource-state barriers; Vulkan transitions map to image layout/access/stage barriers. The renderer's current graph remains a two-pass scene→offscreen→copy path on D3D12/Vulkan. The three-slot TransientTextureAllocator now uses one native heap plus one placed image per frame slot, with native allocation size/alignment and fence-gated reuse. Separate end-to-end tests create two distinct images at the same heap offset, compile non-overlapping graph lifetimes, execute the alias barrier through FrameGraphExecution, render both occupants, and verify final pixels on D3D12/Vulkan. The renderer's present graph currently has only one transient color resource, so no intra-frame VRAM reduction is claimed yet. D3D11/D3D9/GL/WebGL/WebGPU retain their direct paths. Sampled post-process shaders, render-pass merging, multi-queue execution, and a generic user-facing pass callback API remain open. Full contract details and measured limitations are in FRAME_GRAPH_CONTRACT.md.

## 9. SHADER STRATEGY (open questions — tracked, not hidden)

Article Zero forbids third-party runtime code, so shader ingestion is a real research question per backend:

| Backend | Current v1 approach | Remaining scope |
|---|---|---|
| Direct3D | OS `d3dcompiler_47.dll` (Windows-provided; zero bytes shipped by us) | Broader shader ingestion/permutation system is future work |
| Vulkan | Canonical GLSL compiled to SPIR-V at build time via `glslc`; backend matches canonical source | General source ingestion beyond the canonical modules remains open |
| OpenGL | GLSL source strings compiled by the driver | Version-specific dialect/reduced-path coverage per tier |
| OpenGL ES | Intended GLSL ES source path | Backend is unmigrated; Android/EGL device verification remains open |
| WebGL | ESSL 300 (WebGL 2) and ESSL 100 (WebGL 1) canonical sources | Broader shader/material system remains open |
| WebGPU | Canonical WGSL through the browser platform boundary | Broader shader/material system remains open |

Permutation budget stays tiny by design (afternoon pillar): fewer shader permutations than any competitor, precached on background pipes.

## 10. ORIGINAL MIGRATION PLAN (historical; see current status links above)

The table below records the original 2026-11-13 sequencing proposal. Implemented-family status and remaining platform/version verification are maintained in `CURRENT_STATUS.md` and `BACKEND_OPEN_TASKS.md`; do not treat this historical sequence as a current task list.

| Step | Original planned work | Gate recorded at planning time |
|:---:|:---|:---|
| 1 | D3D12 renderer re-home behind `IDevice` | user visual re-verification + 8/8+ tests |
| 2 | Vulkan device/swapchain/pipeline/encoder | same demo on RTX 4060 and Linux if available |
| 3 | OpenGL 4.6 encoder | same demo and diagnostics |
| 4 | GLES 3.2 / WebGPU host paths | per-platform demo |
| 5 | Ancient reduced tiers | honest capability table |

Metal was dropped by Director directive. OpenGL ES remains unmigrated pending mobile device verification.

## 11. CONTRACT CHANGE RULES

1. Only the Contract Owner amends this document; backends never widen it unilaterally.
2. Every amendment updates `rhi_capabilities_tests.cpp` in the same commit.
3. The public RHI surface only ever shrinks or stays flat unless the Director approves growth (Pillar 4).
4. When in doubt: Article Zero, the honesty rule, and the tiers decide.

## 12. CHANGELOG

### v2.3 (2026-11-16 — GPU count-buffer indirect draw and compacted Black-Mesh submission)
- Added SupportsIndirectDrawCount and DrawIndexedIndirectCount for GPU-generated indexed-indirect command counts. D3D12 uses ExecuteIndirect with a count buffer; Vulkan uses vkCmdDrawIndexedIndirectCount when the native entry point is available. Both validate buffer usage/state, ranges, four-byte effective alignment, max command count and the 20-byte command stride. Fixed-count indirect drawing remains the fallback.
- Formal Spike C renderer compacts visible hierarchy nodes per depth, generates dispatch dimensions on the GPU, compacts visible cluster commands and submits with the GPU count buffer.
- Full Debug and Release solution builds passed. Each CTest run registered 39 tests: 38 enabled passed, zero failed, and rhi_vulkan_igpu remained disabled.

### v2.2 (2026-11-16 — GPU-generated indirect compute dispatch and binding-state validation)
- Added the completed GPU-generated indirect compute-dispatch path to the RHI capability surface: SupportsIndirectDispatch and DispatchIndirect, using the 12-byte DispatchIndirectArgs record (three uint32 group dimensions).
- D3D12 records the native dispatch signature through ExecuteIndirect; Vulkan records vkCmdDispatchIndirect. The argument buffer must declare IndirectArgs usage, be in IndirectArgument state, and contain an in-range aligned record.
- Both backends require a fresh current compute-pipeline binding snapshot and every declared storage binding before indirect dispatch. The snapshot is consumed by dispatch. Vulkan binds the immutable per-dispatch descriptor-set snapshot immediately before the indirect command; its ring remains fence-recycled.
- Vulkan RHI regression coverage uses the registered canonical Black-Mesh compute shader: one GPU pass writes dispatch dimensions {3,1,7} into a DeviceLocal indirect-argument buffer; the following indirect dispatch consumes them and readback verifies the output. This avoids testing unsupported arbitrary runtime shader ingestion.
- At the v2.2 snapshot, each CTest run registered 37 tests: 36 enabled passed, zero failed, and rhi_vulkan_igpu remained disabled. RTX 4060 D3D12/Vulkan RHI and renderer GPU-culling integration paths pass.

### v2.1 (2026-11-15 — compute/storage buffers and fixed-count indexed-indirect execution)
- Added ComputePipelineHandle, ShaderStage::Compute, StorageBufferAccess, ComputeStorageBindingDesc, ComputePipelineDesc, whole-buffer BufferState, MemoryResidency::Readback, and the 20-byte DrawIndexedIndirectArgs ABI.
- Added SupportsCompute/SupportsStorageBuffers/SupportsIndirectDraw, CreateComputePipeline, BindComputePipeline, BindStorageBuffer, Dispatch, TransitionBuffer, CopyBuffer, ReadBuffer, and DrawIndexedIndirect. Default methods refuse unsupported backends. D3D12 and Vulkan implement the complete path on the graphics queue.
- DeviceLocal initial data and DeviceLocal+CopyDestination UpdateBuffer use staging. Readback is distinct from HostVisible upload memory and is readable only after HostRead transition plus completion of the exact last-write submission.
- D3D12 uses compute root SRV/UAV descriptors, UAV-capable DeviceLocal buffers, native resource/UAV barriers, a 20-byte ExecuteIndirect command signature, and a readback heap. Vulkan uses descriptor sets/pools, VkComputePipeline, VkBufferMemoryBarrier dependencies, vkCmdDispatch, vkCmdDrawIndexedIndirect, and host-coherent readback.
- At the original v2.1 implementation snapshot, the experimental per-leaf ancestor-chain kernel wrote one fixed indirect command slot per cluster. That implementation was superseded by the later formal Spike C hierarchy visibility path. Current Spike C state is recorded in CURRENT_STATUS.md.
- Wave 10 RHI hardening: D3D12 and Vulkan share the binding-snapshot rule (rebind the pipeline before changing storage bindings after a dispatch). Vulkan uses a fence-recycled descriptor-set ring, avoiding descriptor mutation across already-recorded dispatches. Multi-kernel Vulkan ingestion remains limited to registered build-time SPIR-V modules.
- At the v2.1 snapshot, Debug/Release suites passed 28 enabled tests; one Intel Vulkan-iGPU test remained disabled. This historical count is superseded by v2.3 above.

### v2.0 (2026-11-15 — physical transient heaps, graph execution, GPU timestamps, and queue-ordered fences)
- Added TextureHeapHandle/TextureHeapDesc, CreateTextureHeap, CreatePlacedTexture, AliasingBarrier, SupportsGpuTimestamps, BeginGpuTimestamp, EndGpuTimestamp, LastGpuTimeNanoseconds, and LastGpuTimestampSerial. This is an intentional public IDevice extension; compile-time contract locks were added to rhi_capabilities_tests.cpp and runtime tests cover D3D12/Vulkan.
- D3D12 uses ID3D12Heap + CreatePlacedResource and D3D12 aliasing barriers. Vulkan creates alias-capable images, queries VkMemoryDedicatedRequirements, binds multiple images to shared VkDeviceMemory, and records memory dependencies before occupant changes. Both reject incompatible or out-of-range placements and refuse heap destruction while placed images remain live.
- TransientTextureAllocator now creates native heap-backed placed images in its three fence-protected frame slots. It enforces one outstanding acquired lease, supports cancellation, and has direct tests for slot uniqueness, fence-protected wraparound, resize/reinitialize, and failed-init cleanup.
- FrameGraphExecution owns compiled pass order and applies transitions/alias barriers. D3D12/Vulkan pixel tests compile two non-overlapping image lifetimes and render through the executor's native alias handoff.
- D3D12 timestamp query heaps resolve into readback memory; Vulkan timestamp query pools convert ticks with timestampPeriod. Results are harvested only after their submission fence completes and expose a completed serial so benchmarks do not duplicate stale measurements.
- Vulkan Signal now submits an empty queue operation with a native fence; D3D12 Signal uses the native queue signal. Both reject zero/future fence values; Vulkan completion is monotonic and fence-proven. D3D12 publishes submission serials only after queue signaling succeeds.
- Browser WebGPU verification now reuses the harness-owned engine/device and never constructs a second GPUDevice on the same canvas. Fresh WebGL2/WebGL1/WebGPU builds and CDP pixel checks pass.
- Release paired benchmark logs: docs/benchmarks/2026-11-15-release-paired-20k-d3d12.jsonl and docs/benchmarks/2026-11-15-release-paired-20k-vulkan.jsonl (3 alternating pairs/backend; 120 warmup + 600 measured frames/run; 20k shared-static instances). GPU p50 averages: D3D12 direct 0.117 ms vs graph 0.125 ms; Vulkan direct 0.278 ms vs graph 0.285 ms. CPU p50 averages are mixed. No performance win or VRAM reduction is claimed; graph mode uses 11,796,480 bytes across three transient slots.
- Debug and Release CTest: 24 registered, 23 enabled passed, one documented Intel Vulkan iGPU test disabled. Native timestamp, physical alias, allocator, synchronization, and browser pixel checks pass on the RTX 4060.

### v1.9 (2026-11-15 — texture-state transitions, offscreen targets, and native memory requirements)
- Added TextureState, TransitionTexture, BeginTextureRenderPass, CopyTextureToSwapChain, and GetTextureMemoryRequirements. This is an intentional public IDevice surface extension; unsupported backends return false and retain their previous direct path.
- D3D12 emits native resource-state transitions, renders into RGBA8 offscreen RTVs, and copies to the current swap-chain backbuffer with PRESENT/COPY_DEST transitions.
- Vulkan emits native image layout/access/stage barriers, uses dynamic rendering for offscreen targets, acquires the swap-chain image for transfer, copies to it, and transitions it to PRESENT. The submission wait stage includes TRANSFER.
- Vulkan CompletedValue polls vkGetFenceStatus so transient slots and mapped storage are not reused based on an uncompleted oldest submission serial.
- Renderer executes a two-pass scene → copy-composite graph on D3D12/Vulkan. Other backends remain on the direct path. Three transient color targets are allocated per renderer using native allocation requirements and are reused only after their last submission fence completes.
- At the v1.9 snapshot, pixel-readback tests passed on D3D12/Vulkan and three-run 20k A/B measurements were mixed; no speedup or VRAM-saving claim was made. Physical shared-heap aliasing remained open at v1.9 and was implemented/verified in v2.0.

### v1.8 (2026-11-14 — explicit buffer-update, instance-stream, and completion-wait contracts)
- Added `IDevice::UpdateBuffer`, `SupportsBufferUpdates()`, `SupportsInstanceStream()`, and `SupportsCompletionWait()`. This is an intentional public `IDevice` surface extension; every backend implements the capability declarations, native backend tests cover supported and refused paths, and Emscripten 7.0.0 builds plus headless Chrome pixel runtime checks pass for WebGL2, WebGL1, and WebGPU.
- `persistentMap=true` requires `HostVisible` residency. Update calls reject null data, zero-length writes, invalid handles, and ranges that fail overflow-safe bounds validation. Successful updates do not imply GPU completion; callers must not overwrite in-flight storage.
- Backend update mechanisms are deliberately distinguished: D3D12/Vulkan retained mappings, D3D11 dynamic map/unmap, and OpenGL buffer-update calls. D3D9, WebGL 1.0/2.0, and WebGPU refuse updates.
- The renderer's three-slot instance ring is capability-gated. D3D12 and Vulkan provide the full update + instance-stream + fence-backed completion contract. D3D11 has update and instance-stream support but no completion-wait guarantee; OpenGL has updates and a conservative blocking completion path (glFinish) but does not implement correct base-instance offsets; the remaining backends do not expose the complete path. Unsupported paths use direct draws.
- Completion-wait truth is stricter than submission-counter availability: D3D11's `Flush` and D3D9's `Present`/emulated counter are not GPU-completion proofs; both now report no known completion (0) and refuse `WaitForValue`. OpenGL, WebGL2, and WebGL1 use blocking `glFinish` in `CompletedValue()`/`WaitForValue()`; WebGPU reports its asynchronous `onSubmittedWorkDone` completion counter but cannot synchronously host-wait. GL backends still cannot use the instance ring because they lack correct base-instance offsets or updateable instance buffers.

### v1.7 (2026-11-14 — D3D12 & Vulkan device-local buffers via sub-allocated slabs + staging ring)
- No handle, enum, or desc surface changed: `BufferDesc.residency` already declared `DeviceLocal`; the D3D12 and Vulkan backends **honor** it and the renderer now requests it on D3D12 and Vulkan. This deliberately lifts part of the §-listed v1 "upload-heap-only buffers" limit, measured first per the open-tasks rule.
- Mechanism (D3D12): device-local buffers are **sub-allocated ranges of placed 64 MiB mega-buffer slabs** (one heap + one `CreatePlacedResource` per slab, created lazily; a VB/IB needs only a GPU virtual address range, so there is **no per-buffer placement alignment** — 256-byte sub-allocation). Freed ranges are fence-tagged at Submit and reused first-fit. Initial contents ride a 64 MiB upload-heap **staging ring**: copies are recorded into the next `BeginCommandList` ahead of any draw (one COMMON→COPY_DEST→COMMON barrier pair per touched slab), spans fence-tagged at Submit, no CPU wait per buffer. Arena/staging exhaustion fails honestly, never fakes.
- Mechanism (Vulkan): device-local buffers are sub-allocated ranges of 64 MiB device-local slabs, with initial data copied through a 64 MiB host-visible staging ring. `vkCmdCopyBuffer` records ahead of draws in `BeginCommandList`, followed by a per-slab `VkBufferMemoryBarrier` (TRANSFER_WRITE→VERTEX_ATTRIBUTE_READ | INDEX_READ).
- Rejected intermediates, kept in the record: per-buffer synchronous staging (measured slower, reverted); committed resources per buffer (measured slower — heap commit dominates); per-buffer placed resources at 64 KiB alignment (correct but ~60 KiB wasted per small mesh; exhausted at ~3k unique meshes); 4 KiB per-buffer placement (driver-accepted but **silently wrong pixels** — refused; a driver silently accepting an invalid placement is exactly what Refuse-don't-fake exists for).
- **Measured verdict (RTX 4060, same-session A/B, 30-upload batches and frame workloads):** D3D12 upload throughput 47/49/166 µs per upload vs HostVisible 142/155/349 µs at 4 KiB/64 KiB/1 MiB (2.1–3.2×). Vulkan upload throughput 157/165/287 µs vs HostVisible 118/117/292 µs (1 MiB device-local faster; native VRAM residence eliminates bus traffic). Frame-level validation (renderer mesh buffers on D3D12 through the arena): structural-churn 3k **−27.8%** (2.143 → 1.548 ms median), shared-static +5.6% and transform-mutation +3.0% — within session noise. Vulkan frame-level: 20k shared-static at p50 1.36 ms (734 fps) and 3k unique churn at p50 1.28 ms (785 fps). At the v1.7 historical snapshot, the then-current suite was 17/17 in Debug and Release; identical reference-triangle pixels both residencies. The current v1.8 snapshot is 22/22 enabled tests (one disabled iGPU test; see the header and `CURRENT_STATUS.md`).
- **Renderer default:** mesh buffers are DeviceLocal on D3D12 and Vulkan — the renderer checks the backend API and keeps explicit HostVisible on the other backends that would silently downgrade (GL/D3D11/D3D9/WebGL/WebGPU serve host-visible memory for DeviceLocal today).
- Tests updated in the same commit (rule 2): `rhi_d3d12_tests` and `rhi_vulkan_tests` both render the reference triangle twice — HostVisible and DeviceLocal — with identical pixel assertions.
- **Vulkan device-local staging — RESOLVED and VERIFIED (2026-11-14):** the previously documented blocker (`vkCmdPipelineBarrier_` segfaulting when recorded ahead of draws) was diagnosed and fixed: `encoderSlot_ = slot` was assigned *after* `RecordPendingCopies()`, causing barrier recording to target the wrong command buffer slot across frame transitions. With `encoderSlot_ = slot` set before recording, the pipeline barrier records and synchronizes correctly. Both host-visible and device-local triangle passes render with identical verified pixels (`centroid 110,119,119; corner 5,8,13`), and renderer defaults to DeviceLocal on both D3D12 and Vulkan.
- Raw evidence: `docs/benchmarks/2026-11-14.jsonl` (`type:"upload-bench"` rows for the residency iterations; `opt:"4.1-frame-*"` rows for frame-level validation).

### v1.6 (2026-11-14 — documentation clarification only)
- No `IDevice` surface, capability tier, or normative requirement changed. Rule 2 (tests updated in the same commit) therefore does not require a `rhi_capabilities_tests.cpp` change for this amendment.
- §5 and §6 now state the truth precisely: destruction must respect in-flight GPU use, but the **mechanism varies by backend** (fence-tagged retirement on D3D12/Vulkan; immediate-mode, CPU-backed, or documented browser lifetime paths elsewhere). A tier label no longer implies a native timeline fence or identical non-blocking behavior on every backend.
- §3 gained the WebGL family row (Classic 2.0 / Minimal 1.0); §9 refresh lists the actual shader-ingestion strategy per backend; §10 is explicitly marked as the historical 2026-11-13 migration proposal, with live status delegated to `CURRENT_STATUS.md` and `BACKEND_OPEN_TASKS.md`.
- The implementation summary in the header now reflects all shipped backends and the current CTest snapshot.

### v1.5 (2026-11-14 — the legacy long tail)
- **Direct3D 11 backend (the fallback tier)**: generation {11,0} selected
  explicitly via `DeviceDesc::direct3DGeneration` (`BLACK_ENGINE_BACKEND=d3d11`);
  feature-level cascade 11_1 → 10_0 with tier honesty (11_1+ Advanced, 11_0
  Modern, 10_x Classic); push constants map to a dynamic constant buffer
  (Map/WRITE_DISCARD); event-free immediate-mode submission reported honestly;
  legacy DISCARD swap chain (FLIP upgrade deferred to the optimization
  rewrite — D3D11CreateDeviceAndSwapChain rejects FLIP effects with
  E_INVALIDARG, and factory-created FLIP chains reject GetBuffer(0) with
  DXGI_ERROR_INVALID_CALL before first present; both evidenced during
  bring-up). D3D10 hardware is served by D3D11 at FL 10_x (no standalone
  D3D10 runtime ships on modern Windows).
- **Direct3D 9 backend (the ancient Minimal tier)**: generation {9,0};
  `DrawIndexedPrimitiveUP` user-pointer draws; 16-bit indices only (R32_UINT
  converts at creation, values > 65535 refused with LastError); the 64-byte
  block feeds SetVertexShaderConstantF; SM 3.0 with SM 2.0 fallback via the
  OS d3dcompiler; Depth32_Float requests served by the device's auto-depth
  D24S8 (D3D9 has no float depth — substitution documented in the backend
  header, never claimed); pixel-verified on the Intel UHD.
- **WebGL 1.0 backend (Minimal tier)**: generation {1,0} of the WebGL family;
  ESSL 100 canonical shaders (`glsl-es-100` row in the renderer), no VAO, no
  UBO (per-draw uniform matrix), 16-bit indices converted at creation,
  blocking `glFinish` completion path (not a native or non-blocking fence).
  Fresh headless Chrome pixel verification passes via
  `tools/browser/verify_webgl1.mjs`; the Director's visual demo pass remains
  the separate outstanding gate.
- These three additions realize their documented reduced paths; other registered families/versions remain subject to their own implementation and verification gates.
- `IDevice::ReadSwapChainPixels` is used by native pixel-test suites for per-region
  8-bit RGBA readback. Browser WebGL/WebGPU validation reads through their host
  harnesses rather than exposing native swap-chain readback.
- `DeviceDesc.gpuHint` added: "igpu"/"intel"/"nvidia"/"amd"/"index:N" — a
  backend that cannot honor the hint fails with LastError, never silently
  uses another GPU (the potato-tier verification depends on this honesty).
  WGL cannot select adapters; the OpenGL backend captures GL_RENDERER into
  AdapterName instead and refuses hints honestly.

- **v1.3 (2026-11-13, OpenGL backend migration + WebGL family).**
  - Added the **WebGL** family (priority 6): WebGL 2.0 = Classic tier (GLES 3.0-class features minus compute — WebGL has no compute shaders), WebGL 1.0 = Minimal. Honest tier note: no compute ever in WebGL.
  - Tier model correction: `OffscreenRenderChains` moved from Modern to Classic (MRT/FBO-era capability; WebGL 2.0 and D3D10-class hardware have it, none have compute).
  - **OpenGL backend migrated** (`engine/rhi/rhi_opengl.cpp`): first-party WGL/GL declarations, GL 4.6 core context via WGL_ARB_create_context (3.3 fallback, legacy-1.1 honest floor), GLSL ingested as source compiled by the **driver** (the GL compiler is the platform compiler — same boundary as d3dcompiler), default-framebuffer rendering, UBO push-constant emulation (64-byte block, binding 0), depth from the pixel format. Capability tier reported honestly per the actual context created (Advanced on 4.3+).

- **v1.2 (2026-11-13, Vulkan backend migration).**
  - Added `IDevice::ShaderLanguage()` ("hlsl", "glsl", ...) — the renderer keeps one canonical source per language and supplies the matching variant.
  - **Vulkan backend migrated** (`engine/rhi/rhi_vulkan.cpp`): Vulkan 1.3 dynamic rendering (no legacy render passes), loader loaded dynamically (`vulkan-1.dll` — platform component), two frames in flight, fence-tagged deferred retirement inside the backend.
  - **Shader strategy for Vulkan resolved (§9):** GLSL sources compile to SPIR-V at BUILD time via `glslc` (from the Android NDK toolchain — a build tool, same constitutional category as the C++ compiler; nothing third-party ships or runs inside the engine). `CreateShader` matches the canonical source by exact content and serves the compiled module; other sources are rejected honestly. The Khronos loader-ABI header (`vulkan_core.h`) is a platform header, staged into the build dir (never the repo).
  - Win32-surface ABI subset declared first-party (values are frozen Vulkan ABI).
- **v1.1 (2026-11-13, during the D3D12 re-home).** Gaps found by auditing the frozen v1.0 against the verified renderer — not by speculation:
  - Added shader ingestion: `ShaderHandle`, `ShaderStage`, `IDevice::CreateShader` (engine ships source in its canonical language; Direct3D ingests via the OS compiler — zero bytes shipped by us).
  - `PipelineDesc` now references `ShaderHandle`s (raw blob pointers removed).
  - Added the command-encoder surface: `BeginRenderPass`/`EndRenderPass`, `SetViewport`, `SetPipeline`, `SetPushConstants` (one 64-byte block — the verified demo's exact surface), `BindVertexBuffer`, `BindIndexBuffer` (R32_UINT), `DrawIndexed`.
  - Added `BufferDesc::initialData` (host-visible upload path, the verified renderer's upload-heap semantics).
  - Added `IDevice::AdapterName()` for diagnostics surfaces.
  - v1 scope documented honestly: upload-heap buffers only, single depth-stencil texture, single swap chain per device, fixed vertex layout and root-constant block. All generalizations are explicit future amendments.
- **v1.0 (2026-11-13).** Initial freeze: families, tiers, resource model, sync model, factory honesty.

## Horizon One experimental extension — Graphics Resource Layout V1 (2026-11-21)

This is an explicit opt-in extension, **not** a change to legacy fixed-layout
pipelines and not a promise of parity across all API families.

- `GraphicsResourceLayoutV1` declares a version (1) and borrowed binding
  definitions; the native pipeline copies the required binding information
  at creation. Invalid version, duplicate binding, invalid stage/type and
  out-of-range binding numbers must be rejected.
- The first supported graphics resource is **one fragment SampledTexture2D
  (RGBA8)** with linear clamp sampler. Logical binding N (0-15) maps to
  HLSL `tN/sN` and Vulkan `set=0,binding=N`. D3D12 and Vulkan implement
  this. Other backends must fail closed at pipeline creation.
- `PipelineDesc::graphicsResourceLayoutV1` is mutually exclusive with the
  legacy `sampledColorTextureV1` switch. The old
  `BindSampledColorTextureV1` remains a binding-zero compatibility call;
  `BindGraphicsTexture2DV1` requires an exact declared logical binding.
- Only a single 2D sampled fragment texture is currently implemented in
  this V1 contract. Enumerated cube, uniform, storage and depth-compare
  kinds are *reserved* until their corresponding backend bindings and
  per-draw synchronization have GPU tests.
- Tests prove native binding 3 and matching readback pixels on D3D12/Vulkan,
  reject unsupported/invalid layouts, and verify the pipeline retains its
  binding after the caller mutates its own descriptor memory.
- For complete scope, implementation details and test evidence see
  `docs/BLACK_HORIZON_H0_1C_2.md`.

---
*Initially frozen 2026-11-13 by the Contract Owner under Director Kiacoder; v1.6 is a documentation clarification of the same contract. Files: `engine/rhi/rhi_types.h` (types) · `engine/rhi/rhi_capabilities.{h,cpp}` (registry) · `engine/rhi/rhi_device.{h,cpp}` (device contract + factory) · `engine/rhi/rhi_d3d12.{h,cpp}` (backend #1) · `tests/rhi_capabilities_tests.cpp` + `tests/rhi_d3d12_tests.cpp` (locks).*
