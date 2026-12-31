# BLACK ENGINE — RHI CONTRACT


## Runtime capabilities and supported profile boundaries (2026-12-26)

The API-family/version tier registry is a compatibility contract and roadmap, **not an implementation parity claim**. Ask an instantiated device with `IDevice::RuntimeCapabilities()`, or `Renderer::DeviceV1().Capabilities()` / `RendererDiagnostics::runtimeCapabilities`. The report has a device-present flag, family, tier, and named optional feature bits; an unknown bit is false. No device means no advertised optional features.

| Implemented backend | Buffer updates | Instance stream | Prove completion | Compute | Storage buffers | Indirect draws |
|---|---|---|---|---|---|---|
| D3D9 Windows | No | No | No | No | No | No |
| D3D11 Windows | Yes | Yes | No | No | No | No |
| OpenGL Windows | Yes | No | Yes (bounded sync wait) | No | No | No |
| Vulkan Windows | Yes | Yes | Yes | Yes | Yes | Yes |
| D3D12 Windows | Yes | Yes | Yes | Yes | Yes | Yes |
| WebGL 1 preview | Yes (vertex and converted index) | No | Yes (explicit finish) | No | No | No |
| WebGL 2 preview | Yes (vertex, index and uniform buffers) | Yes (64-byte matrix stream) | Yes (explicit finish if needed) | No | No | No |
| WebGPU preview | Yes (CPU-owned preview profile; pre-use ordered matrices) | Yes (explicit matrix pipeline and automatic renderer ring) | No | No | No | No |

This is the currently exposed RHI path, not every feature the platform API can theoretically implement. The browser rows describe compiled preview implementation queries, not new physical browser hardware qualification. Actual availability also depends on creating the requested device successfully. Indexed baseline triangles/present are separate from these optional bits. The new WebGPU buffer-update implementation passes C++ transport and deterministic JavaScript byte-preservation tests; actual adapter copy/map verification remains required before runtime qualification. Full browser Black-Mesh streaming, Horizon PBR/materials, native compute and indirect paths remain separate feature gaps. GPU timestamps, sampled D32, MRT counts, depth-only regions, ordered updates, sampled compute, indirect count/dispatch and packed ranges have their own runtime bits. Native Vulkan timeline activation is separately reported by submission statistics; completion-wait support does not by itself imply a native timeline semaphore. On THINKCOCO, the 26 Dec RTX 4060 native material verification reported D3D12 bitmask 128575 (MRT2/3/4 and sampled-compute support not exposed by the queried interface) and Vulkan 131071. Intel UHD D3D9, D3D11 and OpenGL actual smoke tests verified the legacy rows. These snapshots are evidence of the tested device, not promises for every driver.

`RendererProfileV1::NativeHorizonV1` rejects D3D9, D3D11 and OpenGL before device creation, and validates sampled D32, compute, storage and completion-wait support on an allowed actual D3D12/Vulkan device. Legacy backends keep their ordinary preview; no silent cross-generation fallback or newly promised mobile/Linux capability. Feature-specific RHI calls retain their explicit unsupported behavior.


## External research pointer (2026-12-21, non-normative)

See the [Unreal PSO case studies](research/UNREAL_59_ENGINE_LESSONS_2026-12-21.md) for cold-start, descriptor equality and packaged re-register test proposals. No RHI contract changed.


## Implementation mapping for baked sky (2026-12-20)

No RHI ABI change. The optional HDR sky uses the existing fragment uniform at binding 10 and sampled RGBA8 texture at 11 in the texture-plus-uniform layout, an existing fullscreen vertex/index ring and depth-disabled drawing. Texture replacement waits for previous use; changing settings does not require reupload. Vulkan verified; D3D12 startup unverified.

[Project Horizon cumulus guide](PROJECT_HORIZON_CUMULUS_SKY.md)

> **2026-11-29 implementation reconciliation:** Normative version is unchanged. Older implementation notes/test counts below are historical. Current registry is 334 entries, not a pass count; native Vulkan/D3D12 are primary acceptance targets. Existing reduced-backend capability boundaries and intermittent teardown remain. [Current status](CURRENT_STATUS.md).

> **2026-11-23 live-state note:** H3.4 [last committed checkpoint](REPOSITORY_CHECKPOINT_2026-11-23.md) is historical. The live, uncommitted H3.6A.1 worktree and qualified CTest status are in [CURRENT_STATUS](CURRENT_STATUS.md). This RHI v2.3 contract version does NOT determine Black-Horizon milestone, and its old test count is not current.
> **Status:** v2.3 — 2026-11-16 (changelog §12) · Contracts are the engine; subsystems are plug-ins to them.
> Current implementation summary: native backends include D3D12, D3D11, D3D9, Vulkan, and OpenGL; browser/WASM backends include WebGL 2, WebGL 1, and WebGPU. OpenGL ES remains unmigrated. D3D12/Vulkan implement compute/storage, direct and GPU-generated indirect dispatch, fixed-count indexed-indirect drawing, GPU count-buffer indexed-indirect drawing, bounded multi-resource material layouts, and the accepted H3 atmosphere LUT/background proof paths; other backends refuse unsupported RHI paths. Backend tier claims are API capability mappings; complete engine-path support is queried separately. Current verification coverage and harness caveats are tracked in [CURRENT_STATUS.md](CURRENT_STATUS.md) and [Black Forge](BLACK_FORGE_TASK_ROADMAP.md); [BACKEND_OPEN_TASKS.md](BACKEND_OPEN_TASKS.md) and [REPOSITORY_CHECKPOINT_2026-11-23.md](REPOSITORY_CHECKPOINT_2026-11-23.md) preserve dated details, not live test counts.
> Browser qualification: [Browser workflow run 51797577059](https://github.com/kiacoder/black-engine/actions/runs/51797577059) at main commit e1d3afd (2026-12-25) passed all seven jobs: Emscripten 4.0.9 and 7.0.0 compiled, linked and validated WebGL 1, WebGL 2 and WebGPU; all four hosted WebGL smoke lanes passed. Hosted WebGPU runtime was NOT RUN on the three WebGPU lanes because no adapter was available. The exact CI-built WebGPU artifacts (4.0.9: 17853381274; 7.0.0: 17853226533) passed all eight strict local Chrome scenarios on THINKCOCO after manifest and hash verification, with zero device errors. See [platform build evidence](PLATFORM_BUILD.md#experimental-browser-preview). These are experimental sample-preview results, not native renderer or full scene parity.

---

### Browser queue completion and host input contract (2026-12-26)

The WebGPU preview uses one positive i32 ordinal issued by the first-party JavaScript queue shim for both submitted command encoders and explicit IDevice::Signal() markers. The C++ backend adopts that ordinal directly, including the existing shared queue baseline. Signal observes already queued work, never submits an unsubmitted command encoder; an open frame is refused. Rejected queue markers issue no ordinal, and the finite ABI refuses exhaustion instead of wrapping. Asynchronous completion callbacks are monotonic, tied to the originating device, and a rejected completion never claims success. A queued submission remains issued even if completion observation fails; resource retirement conservatively waits for proven completion. SupportsCompletionWait() stays false: this is asynchronous polling, not synchronous GPU wait support.

WGSL compilation remains asynchronous: successful CreateShader publishes a provisional handle, not a validated shader. The first-party shim exposes per-module pending/validated/rejected/retired state, identifies the exact module in diagnostics, and refuses pipeline creation from a known failed module; it cannot synchronously wait for promises on the browser main thread. The shader path accepts independently validated WGSL vertex and fragment modules with explicit bounded entry names. Fixed position/color/WVP, one logical RGBA color target, D32 depth, opaque triangle-list preview layout remains; unsupported material/stream/raster options fail closed. Browser entry points reject non-positive/out-of-range startup dimensions before conversion or context allocation; negative/nonfinite frame timesteps are rejected without movement or rendering, and valid timesteps retain the 0.05-second clamp.

Qualification is deliberately split: deterministic JavaScript queue/compiler tests; strict native C++ backend tests using an ABI-shaped transport fake; actual compiled browser preview entry-point and WebGPU queue/upload/retirement probes when the adapter is available. If WebGPU is unavailable, real runtime remains NOT RUN, not a graphics pass. Native feature parity, GPU-writable/local buffer updates, indirect rendering, arbitrary resource layouts and material support remain separate improvement work. WebGPU exposes the explicit SupportsStorageComputeV1 scope: standalone WGSL compute pipelines with up to eight storage bindings (read-only or writable), DeviceLocal four-byte-aligned buffers, immutable binding snapshots per dispatch and queue-ordered asynchronous completion. Standalone compute commands do not configure a surface or modify canvas snapshots. The scoped SupportsStorageComputeIndirectV1 extension permits compute passes followed by one ordinary preview render pass in the same encoder, native dispatchWorkgroupsIndirect and fixed-count drawIndexedIndirect (up to 1024 20-byte records, zero firstInstance), using four-byte-aligned DeviceLocal IndirectArgs buffers. TransitionBuffer records a logical indirect-argument declaration for the current encoding; writes invalidate it and WebGPU automatically synchronizes distinct passes. The shared encoder has one logical owner until submit or abort. The explicit SupportsComputeUniformTransferV1 scope adds whole read-only compute uniform bindings (including CPU-owned uniforms), aligned distinct GPU buffer copies with per-recording CopySource/CopyDestination declarations, and one bounded asynchronous host-readback request per logical device (16 MiB per request, 32 MiB shared staging budget). Requests copy after previously submitted work; poll returns pending, exact consumed bytes, failure or invalid span without blocking. Cancelled staging remains charged until safe actual destruction. GPU-written copy destinations cannot bypass a CPU shadow. The explicit SupportsSampledComputeTextureUploadV1 scope adds DeviceLocal 2D RGBA8_UNORM and RGBA8_SRGB mip chains, aligned pitched HostVisible CopySource uploads before render, explicit recording-local CopyDestination/ShaderRead state, and samplerless WGSL textureLoad bindings in storage compute. Texture bindings are typed and retained until submission/retirement; a separate 14-texel GPU proof covers odd-width base and mip one with independent linear/SRGB references. The explicit SupportsSampledColorPreviewV1 scope adds an ordinary indexed graphics pipeline using PipelineDesc::texcoordStreamV1 plus sampledColorTextureV1, a separate float2 UV stream (WebGPU physical slot 1, shader location 6), fixed linear min/mag/mip clamp sampler (WGSL group 1 texture binding 0, sampler binding 1), and per-texture immutable bind groups across draws. A valid per-recording ShaderRead declaration must precede the render pass. The proof checks four exact RGBA samples including linear and SRGB, bilinear filtering, mip selection and alternating textures. Instanced textured draws, arbitrary material/resource layouts, GPU-generated count draws, instanced indirect firstInstance, render-to-compute chains, render targets beyond preview, general buffer transitions and synchronous readback remain unsupported; broad native SupportsCompute/SupportsStorageBuffers/SupportsIndirectDraw/SupportsIndirectDispatch remain false. A real mixed-encoder probe produces dispatch dimensions on GPU, generates four draw records via indirect compute, and checks three green and one clear exact pixel samples. The real browser proof independently compares 16 uint32 outputs (64 bytes) across two GPU dispatches and verifies resource retirement; host tests alone do not count as actual adapter execution. WebGPU now implements explicit CreateInstancePipelineV1 with slot 1 64-byte 4x float4 matrices at locations 2-5 and native drawIndexed instanceCount/firstInstance; rejects stale/invalid logical ranges and aborts failed recordings. The existing ordinary pipeline remains unchanged, and ordinary repeated draws use the native count. A bounded offscreen pixel probe on the same device exercises actual indexed instancing without reconfiguring the canvas. The renderer now selects a separate canonical WGSL matrix pipeline and uses the existing dirty transform ring via QueueOrderedInstanceUpdateV1 before the active encoder binds that destination. Earlier submitted GPU reads precede queue.writeBuffer, future commands follow it; reject any upload after the buffer is referenced in the current recording. Generic pending-recording UpdateBuffer remains refused. This path does not claim synchronous completion-wait support, does not alter native ring waits, and falls back to the original ordinary pipeline if the optional instance layout is unavailable. Actual adapter qualification includes nonzero offsets with a prior submission in flight and renderer three-slot transform updates/reuse plus exact pixel restoration.

### WebGPU preview lifetime, canvas format and capture policy (2026-12-26)

The preview now keeps resources removed during an open or ended-but-unsubmitted command list alive until that encoder is submitted or explicitly aborted. The JS shim batches resource retirement at queue tail for buffers, depth textures, shader modules and pipelines; C++ destruction schedules every still-owned slot and private uniform page, not just previously retired entries. Only the renderer owning the canvas releases its surface. Pending pixel maps drain independently; snapshots, staging buffers and retired context state wait for actual queue completion, with uncertain resources not explicitly destroyed.

The platform's preferred RGBA8/BGRA8 canvas format selects the actual canvas/pipeline format; public readback always returns logical RGBA. Verification capture is explicitly enabled when a snapshot is needed, with no full-frame copy or snapshot allocation during ordinary play. The preview harness retains capture only during sample verification (or deliberate diagnostic mode) and re-enables it when required. Independent WGSL vertex and fragment modules and bounded ASCII entry names are supported through the fixed preview pipeline; asynchronous shader/pipeline validation remains explicit. The first-party wasm32 C ABI checks representable spans rather than claiming wasm64/native WebGPU. Resource IDs and submission ordinals refuse exhaustion instead of wrapping.

Tests: actual C++ backend against the controlled transport checks recording/abort and complete teardown plus distinct shader IDs and entry lengths. Deterministic JS tests cover batched/idempotent release, rejection safety, exact BGRA-to-RGBA pixel readback, two play frames with no snapshot copy, opt-in capture and pending-map surface teardown. The available-adapter browser smoke additionally validates an independent real WGSL stage pipeline, all probe resources released, preferred canvas, and exact clear pixel after capture is restored. Actual runtime remains an explicit qualification gate, not inferred from mocks or compilation.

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
- **Typed resource handles (2026-12-26):** All nine resource handle families retain their two-word value layout, but implicit raw-to-typed and cross-family conversions/assignments are rejected at compile time. Backends use a shared typed slot table (`engine/rhi/rhi_slot_table.h`); a failure helper can yield only a null resource handle. Slot lookup validates type, occupancy and generation; exhausted generations retire the slot permanently instead of wrapping. When deliberately recovering a raw handle, the caller must explicitly name its destination type and respect device/table provenance. A raw value is not a cross-device capability. The contract test checks all nine types and deterministic slot reuse, stale rejection, generation exhaustion, live traversal and terminal teardown.
- **D3D9 lost-device recovery (GPU-08, 2026-12-26):** A lost Present fails honestly and clears cached immediate bindings. Before opening the next frame, D3D9 polls TestCooperativeLevel on the creating thread; no Reset while DEVICELOST, one native Reset when permitted, preserving the accepted extent until success. CPU-backed buffers, implicit auto-depth and shader/declaration ownership survive the scoped reset. The Windows app defers D3D9 resize out of WM_SIZE and polls transient lost-device recovery every 250 ms without consuming the ordinary three-failure budget. Fatal/unrelated failures retain that budget. See the [Microsoft lost-device contract](https://learn.microsoft.com/en-us/windows/win32/direct3d9/lost-devices). Physical lock/display-driver failure is not induced by the regression test.
- **Audited limit telemetry (A3-LIMIT-01, 2026-12-26):** The shared limits header names the ten enforced budgets for local-light count, OBJ partitions/geometry entries, aggregate static parts/vertices/indices, render extent and JPEG dimension/pixels/encoded size. Ceilings remain unchanged; real runtime rejection records a structured kind, observed value and maximum, with a consumable thread-local record and per-kind count/largest rejection snapshot. Valid calls and compile-time checks never touch telemetry. Query the structured API rather than parsing a human diagnostic; ConsumeLastExceeded() can clear a prior record before an operation. Parser/vendor-internal failures that do not yield an observable size are not invented as limit events.
- **Scene clip-Y orientation (BE-058, 2026-12-26):** A single scene orientation helper owns camera projection Y reflection, sky background ray Y, four eager material winding families and the sparse reflected/single-sided material winding policy. Vulkan's positive-height viewport gets exactly the prior Y-column/ray/winding reflection; D3D, GL and browser families keep their prior convention. Raw RHI viewport/winding, fullscreen vertices/LUT UVs, shadow-space matrices and readback bytes are unchanged. Existing raw cross-API image comparison remains the acceptance gate and does not normalize or flip captures to pass.
- **Material snapshot and lazy pipeline policy (2026-12-26):** Native first-use material pipelines cache authored sampler and raster variants without eager cross-product creation; diagnostic materialPipelineVariants is the count of resident variants. Descriptor snapshots retain generation-checked resource/state validation, default to the 256-entry command-list-local multi-material cache, and use epoch-based invalidation. BLACK_ENGINE_MATERIAL_SNAPSHOT_REUSE=0 disables reuse, 1 uses the last-entry path, unset/2 enables multi. D3D12 binds one contiguous pixel descriptor table covering all material SRV/CBV ranges, Vulkan one descriptor set, with diagnostic descriptorSetOrTableBinds counting actual calls. No shader ABI or quality settings change.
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
- **Instance-stream capability (v1.8):** `SupportsInstanceStream()` is true only when `BindInstanceBuffer` plus `DrawIndexedInstanced` consume the instance stream with correct `firstInstance` offsets across multiple mesh runs. A tier's `Feature::Instancing` declaration alone is not proof that the backend implements this engine path. WebGL2 now implements the canonical 64-byte matrix stream: validates the complete logical instance range, rebases four vertex attributes to each nonzero firstInstance, retains native instanced draws, refuses invalid/stale streams and restores uniform WVP for ordinary draws. A real multi-run pixel probe covers firstInstance 1 and 3; hosted runtime qualification remains required. Renderer diagnostics must prove actual automatic instancing, and test instrumentation distinguishes explicit frame-ring waits from forbidden non-explicit GL drains. A reused slot may legitimately require an explicit browser wait; no performance gain is asserted until measured. The renderer enables its update ring only when instancing, instance streams, buffer updates, and a real completion wait are all supported.
- **GPU timestamp capability (v2.0):** Timestamp methods default to unsupported. Only backends with a native query implementation return true; the current implementation is D3D12 and Vulkan. Browser and legacy backends retain their direct paths and do not fabricate GPU timing.
- **Compute and indirect encoding (v2.1–v2.3):** `SupportsCompute`, `SupportsStorageBuffers`, and `SupportsIndirectDraw` and SupportsIndirectDispatch describe complete engine RHI paths, not merely API-level shader support. The current implementation is D3D12/Vulkan only. Compute dispatch is recorded on the current graphics queue and is forbidden inside a graphics render pass. Pipelines declare storage binding numbers/access; runtime ranges must match those declarations and satisfy backend alignment. `BindComputePipeline` starts a fresh binding snapshot; after a dispatch, bind the pipeline again before modifying any storage binding. Unchanged bindings may be dispatched again without rebinding. DispatchIndirect consumes the current binding snapshot and requires a DispatchIndirectArgs record in a valid IndirectArgument buffer state. Vulkan binds the immutable descriptor-set snapshot immediately before the indirect command. Vulkan's descriptor-set ring is bounded at 256 pipeline binds per pipeline per frame slot; exhaustion returns a diagnostic rather than overwriting a descriptor set referenced by recorded work. DrawIndexedIndirect remains the fixed-count path. SupportsIndirectDrawCount and DrawIndexedIndirectCount expose GPU-generated command-count submission when the backend has the native entry point. D3D12 uses ExecuteIndirect with a count buffer; Vulkan uses vkCmdDrawIndexedIndirectCount. Both validate argument/count buffer states, ranges, alignment, maximum count and command stride. A fixed-count fallback remains available. Async compute and queue ownership transfer are not exposed.

## 8. FRAME GRAPH (data, not code — per the Master Plan)

Passes declare resource usage (reads/writes); the compiler derives dependencies, stable order, abstract transitions, inclusive lifetimes, and alias slots. v0.3 adds FrameGraphExecution: a generic compiled-pass scheduler that applies resource transitions and alias handoffs in compiled order while the renderer supplies each pass body. Frame Graph v0.3 remains texture-only: formal Spike C records compute/storage-buffer transitions and indirect commands directly through the RHI; buffer resources/hazards are not yet part of the graph compiler. D3D12 transitions map to resource-state barriers; Vulkan transitions map to image layout/access/stage barriers. The renderer's current graph remains a two-pass scene→offscreen→copy path on D3D12/Vulkan. The three-slot TransientTextureAllocator now uses one native heap plus one placed image per frame slot, with native allocation size/alignment and fence-gated reuse. Separate end-to-end tests create two distinct images at the same heap offset, compile non-overlapping graph lifetimes, execute the alias barrier through FrameGraphExecution, render both occupants, and verify final pixels on D3D12/Vulkan. The renderer's present graph currently has only one transient color resource, so no intra-frame VRAM reduction is claimed yet. D3D11/D3D9/GL/WebGL/WebGPU retain their direct paths. Sampled post-process shaders, render-pass merging, multi-queue execution, and a generic user-facing pass callback API remain open. Full contract details and measured limitations are in FRAME_GRAPH_CONTRACT.md.

## 9. SHADER STRATEGY (open questions — tracked, not hidden)

Article Zero prohibits third-party runtime shader middleware in the RHI (see [dependency scope](MASTER_PLAN.md#article-zero--original-runtime)); its bounded asset-ingress exceptions do not change this restriction. Shader ingestion is a real research question per backend:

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

The table below records the original 2026-11-13 sequencing proposal. Implemented-family status and remaining platform/version verification are maintained in [CURRENT_STATUS](CURRENT_STATUS.md) and [Black Forge](BLACK_FORGE_TASK_ROADMAP.md); do not treat this historical sequence or the dated Black-Mesh ledger as a current task list.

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
- At this changelog checkpoint, browser WebGPU verification reused the harness-owned engine/device and never constructed a second GPUDevice on the same canvas. Fresh WebGL2/WebGL1/WebGPU builds and CDP pixel checks passed. For the later two-SDK qualification, see the current browser qualification note above.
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
- Backend update mechanisms are deliberately distinguished: D3D12/Vulkan retained mappings, D3D11 dynamic map/unmap, and OpenGL buffer-update calls. D3D9 refuses updates. WebGL1 supports HostVisible+persistentMap vertex and R32_UINT logical index buffers. Index allocation/update converts to R16 on the GPU; partial byte writes stage and validate every affected index before publishing, reject results above 65535, and use bounded shadows (64 MiB per allocation, 128 MiB total). Null initial data allocates zero-filled logical indices rather than an empty physical buffer. WebGL2 supports updateable vertex, index and uniform buffer allocation and in-place byte ranges; WebGL1/2 preserve prior bindings and reject unsupported residency, usages and overflow-safe out-of-bounds ranges. Both use GL bufferSubData on the immediate ordered context, with no mapped pointer. Uniform allocation/update on WebGL2 does not imply arbitrary resource layout binding; WebGL1 still lacks uniform buffer objects. WebGPU preview supports CPU-owned HostVisible+persistentMap vertex/index/uniform buffers (optional copy flags), with arbitrary in-bounds byte ranges via queue.writeBuffer. A CPU shadow preserves neighboring bytes on four-byte aligned uploads; odd logical sizes use zero-filled physical padding. The shadow is bounded to 64 MiB per buffer and 128 MiB total; GPU-writable storage, sparse and readback residency are refused. Updates before recording enter the same ordered queue after prior submitted draw work; updates during an unsubmitted recording are refused. No synchronous host wait, GPU-copy destination path, arbitrary storage layouts or native renderer parity is implied.
- The renderer's three-slot instance ring is capability-gated. D3D12 and Vulkan provide the full update + instance-stream + fence-backed completion contract. D3D11 has update and instance-stream support but no completion-wait guarantee; OpenGL has updates and native GL sync markers with bounded explicit waits but does not implement correct base-instance offsets; WebGL2 now provides the complete RHI capability declaration with per-run rebasing and explicit waits, WebGPU uses the queue-ordered pre-use matrix upload exception instead of a synchronous fence wait, and the remaining backends do not expose the complete path. Unsupported paths use direct draws.
- Completion-wait truth is stricter than submission-counter availability: D3D11's `Flush` and D3D9's `Present`/emulated counter are not GPU-completion proofs; both now report no known completion (0) and refuse `WaitForValue`. OpenGL and WebGL2 issue bounded GL sync markers and poll without blocking in `CompletedValue()`. OpenGL explicit waits use a 10-second client-wait budget. WebGL2 may still use `glFinish` for explicitly requested synchronous proof because browser client-wait timeouts are restricted. WebGL1 has no sync objects: its nonblocking query returns the last explicitly proven serial and only an explicit wait drains the context. GL object deletion relies on the implementation retaining already-issued commands, not on a per-delete drain; WebGPU reports its asynchronous `onSubmittedWorkDone` completion counter but cannot synchronously host-wait. WebGL2 now provides the instance-stream, byte-update and explicit completion capabilities required by the ring; browser renderer-level feature qualification remains separate. WebGL1 and desktop OpenGL do not yet provide the complete instance-stream path.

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
- Native D3D12/Vulkan graphics support an opt-in single fragment
  **SampledTexture2D (RGBA8)** with linear filtering and versioned per-binding
  U/V Clamp/Repeat addressing (Clamp remains the compatibility default). The
  H0.1C.3 second supported layout is **exactly two RGBA8 SampledTexture2D bindings
  plus one fragment UniformBuffer**, all with distinct logical slots 0-15.
  Logical texture N maps to HLSL `tN/sN` and Vulkan `set=0,binding=N`;
  logical uniform N maps to HLSL `bN` and Vulkan
  `set=0,binding=N` with a uniform-buffer descriptor. Other backends
  must fail closed at pipeline creation.
- `PipelineDesc::graphicsResourceLayoutV1` is mutually exclusive with the
  legacy `sampledColorTextureV1` switch. The old
  `BindSampledColorTextureV1` remains a binding-zero compatibility call;
  `BindGraphicsTexture2DV1` requires an exact declared logical binding.
- `BindGraphicsUniformBufferV1(command,binding,buffer)` requires a
  HostVisible uniform-use buffer of at least 256 bytes. For the three-
  binding layout, both textures and the uniform must be bound and valid
  before an indexed draw; otherwise it is skipped and `LastError` is set.
  D3D12 emits a three-descriptor same-page immutable snapshot; Vulkan
  emits one immutable descriptor set with two image samplers and a UBO.
  Caller must not mutate uniform *contents* while in-flight GPU draws
  still reference the bytes. Other multi-resource layouts, storage/
  depth-compare kinds and arbitrary resource arrays remain unsupported.
  H0.2B separately supports one fragment TextureCube binding.
- **H1.0B.1:** `PipelineDesc::texcoordStreamV1` opts into a
  separate per-vertex `float2 TEXCOORD0` (HLSL) / location 7
  (Vulkan) stream in vertex slot 3, stride exactly 8, without
  altering the 24-byte legacy MeshVertex or normal stream at slot 2.
  `BindTexcoordBufferV1` validates binding usage, size, stride
  and pipeline state, while a required-but-unbound UV0 stream blocks
  indexed draws. The new HLSL/GLSL vertex shaders interpolate UV0
  into the GGX fragment stage. Actual UV-dependent D3D12/Vulkan
  pixels match (texture interior 106,137,79; corner 171,111,104).
- **H1.0B.2:** appended `TextureFormat::RGBA8_SRGB` while preserving
  older enum values. Native committed 2D color images and compatible
  graphics pipelines use a real D3D12 SRGB RTV/SRV or Vulkan
  `VK_FORMAT_R8G8B8A8_SRGB`; sampling performs hardware decode
  before linear filtering. Native texture-to-buffer copies of SRGB
  images permit checking encoded raw texels (~124,218,89 for
  linear .2,.7,.1); the same UV/GGX/HDR test then checks decoded
  linear radiance against the CPU BRDF. H1.0B.2 by itself did **not**
  claim authored image upload, SRGB placed alias images or glTF material
  integration; H1.0B.4 below adds the bounded committed-image upload path.
- **H1.0B.3:** `MaterialAssetV1` has a separately validated CPU/Scene
  contract for explicit RGBA8 `SRGB` vs `Linear`, independent
  UV wrap modes, base factors and metallic/roughness. MeshData may
  hold `shared_ptr<const MaterialAssetV1>`; malformed assets
  are refused by Scene.
- **H1.0B.4:** `CopyBufferToTexture2DV1` uploads one complete
  RGBA8_UNORM/RGBA8_SRGB committed Texture2D from a HostVisible
  CopySource buffer. Source offset is 512-byte aligned; row pitch is
  256-byte aligned and at least width*4; destination must already be
  CopyDestination. The call performs no hidden transitions or waits.
  Exact-byte UNORM/sRGB upload/copyback passed on native D3D12/Vulkan.
  `Renderer::Render` now consumes supported immutable MaterialAssetV1
  owners for classic HDR draws via a weak-owner GPU texture/UBO cache.
- **H1.0B.5:** sampled graphics bindings carry independent `addressU` /
  `addressV` modes. D3D12 static samplers and Vulkan samplers implement
  Clamp or Repeat per binding; renderer material pipeline variants select
  the authored `MaterialAssetV1::wrapU/wrapV`. Both APIs return the exact
  expected four-corner probe colors for CC/RC/CR/RR, and Repeat/Repeat
  renderer output matches the CPU oracle at (96,162,61).
- **H1.0B.6:** Texture2D `mipLevels` may declare the valid full chain.
  `CopyBufferToTexture2DMipV1` uploads one explicit RGBA8_UNORM/SRGB mip
  from a HostVisible CopySource buffer, using 512-byte source-offset and
  256-byte row-pitch alignment and the mip's shifted extent. D3D12 SRVs
  and Vulkan image views expose all declared levels; native samplers permit
  nonzero LOD. An explicit LOD1 GPU probe returns the separately uploaded
  (17,203,91) on both APIs. Renderer-authored base-color mips are generated
  deterministically on CPU with linear-light RGB filtering, sRGB re-encode,
  linear alpha and full-footprint area filtering for odd dimensions.
- **H1.0B.4 graphics constants:** `normalMatrixV1` is independent of
  `directionalLightingV1`. D3D12 records the root index of each active
  optional constant block. Vulkan declares only active push-constant
  ranges while retaining the stable ABI byte offsets. A backend/device
  still must satisfy the highest active ABI offset/size.
  See `docs/BLACK_HORIZON_H1_0B.md`.
- H1.0A adds a tested fragment consumer of the existing joint
  environment/material/light layout: **`GpuTexturedPbrV1`** is a
  validated, exactly 256-byte UBO with linear base factor, metallic,
  roughness, surface-to-light direction/intensity, light color and
  camera/view direction. It runs Cook–Torrance GGX direct lighting
  using the pre-existing world-normal vertex stream, a sampled
  RGBA8 material texture and an independently bound HDR Cube.
  Fragment output is linear `RGBA16_Float` **before** a second
  tone-mapping pass; both native APIs pass 7 CPU-oracle-checked
  GPU material cases. The optional unfiltered Cube contribution is
  a diagnostic only, default zero, **not IBL**. 2D sampling currently
  uses fixed UV=(0.5,0.5) and RGBA8_UNORM data treated as linear;
  no general glTF sRGB/UV material workflow is implied.
  See `docs/BLACK_HORIZON_H1_0A.md`.
- **H3.2 atmosphere LUT layout:** `IsGraphicsUniformOnlyLayoutV1`
  accepts exactly one fragment `UniformBuffer` and no sampled resources.
  D3D12/Vulkan multi-resource snapshots permit zero sampled images for this
  bounded case, and Vulkan descriptor-pool sizing omits zero-count descriptor
  types. The first consumer is the **256x64 RGBA16F** atmosphere
  transmittance LUT with a 128-byte `GpuAtmosphereV1` payload in a
  backend-aligned 256-byte HostVisible UBO. Five native half-float LUT probes
  match the CPU atmosphere oracle with **0.000477672 max absolute error** on
  both APIs.
- **H3.3 atmosphere dependency layout:** `IsGraphicsTextureUniformLayoutV1`
  accepts exactly one fragment `SampledTexture2D` plus one fragment
  `UniformBuffer`. The **32x32 RGBA16F** multiple-scattering pass binds the
  H3.2 transmittance LUT at logical binding 11 and `GpuAtmosphereV1` at
  binding 10, so higher-order scattering consumes the accepted transmittance
  result instead of maintaining a second transport model. Five native
  D3D12/Vulkan raw-half probes match the CPU `Psi_ms` oracle with
  **4.25056e-05 max absolute error**. See
  `docs/BLACK_HORIZON_H3.md`.
- **H1.0G / H2 Scene-light layout:** `IsGraphicsSceneLitPbrLayoutV1`
  accepts the bounded classic PBR descriptor family with 2-4 fragment
  `SampledTexture2D` resources, exactly one fragment `SampledTextureCube`,
  and exactly two fragment `UniformBuffer` resources. Binding 5 is the
  immutable per-material `GpuTexturedPbrV1` block; binding 9 is the shared
  per-frame Scene-light block using the existing 64-byte
  `GpuDirectionalLightingV1` payload inside a backend-aligned 256-byte
  HostVisible UniformBuffer. D3D12 and Vulkan descriptor snapshots preserve
  both UBO bindings independently. The renderer uses a three-slot
  fence-protected Scene-light ring, so a time-of-day edit updates one
  64-byte payload for the current slot without rewriting material UBOs or
  rebuilding geometry. Native D3D12/Vulkan renderer proof changes the
  accepted imported material from (1,1,7) to (0,0,0) when only the Scene Sun
  rotates behind the surface, with zero scene reconciliations and transform
  refreshes. Legacy one-UBO layouts remain valid and tested. See
  `docs/BLACK_HORIZON_H1_0G.md`.
- H0.2C.3B.2 adds `IsGraphicsEnvironmentMaterialLayoutV1`,
  accepting one fragment `SampledTexture2D`, one fragment
  `SampledTextureCube` and one 256-byte HostVisible
  `UniformBuffer` in a single versioned graphics pipeline,
  in any declaration order. Binding numbers are unique 0..15.
  D3D12 creates native 2D/Cube SRVs with two static samplers and one
  CBV; Vulkan creates a combined 2D/Cube sampler plus uniform
  descriptor set. Both systems validate texture dimensionality,
  state and declared slot at bind/draw and allocate immutable
  per-draw descriptor snapshots. Wrong kinds and incomplete draws
  fail closed. Ordered and shuffled layouts yield identical
  D3D12/Vulkan GPU pixels: left (172,98,70), right (138,98,114),
  including **352 additional draws** crossing D3D12 1024-slot
  descriptor pages and Vulkan 32-set pools. This is a shader-binding
  contract, not physically based environment illumination.
  See `docs/BLACK_HORIZON_H0_2C_3B_2.md`.
- H0.2C.3B.1 extends native D3D12/Vulkan **placed** 2D
  `RGBA16_Float RenderTarget|Sampled` textures and uses them in the
  production renderer's opt-in HDR scene graph. The existing
  `TransientTextureAllocator` supplies three fence-protected scene
  color images, the scene pass writes HDR, the compiled FrameGraph
  moves the image to ShaderRead, and a second graphics pass samples
  it per-pixel and writes a Reinhard-mapped RGBA8 swapchain image.
  `BLACK_ENGINE_HDR_SCENE=1` and validated fixed
  `BLACK_ENGINE_HDR_EXPOSURE` opt in; legacy RGBA8 copy behavior
  remains the default. `FrameGraph` alias compatibility now includes
  dimension/mip count. D3D12 and Vulkan renderer pixel tests match
  exactly at two resolutions; see `docs/BLACK_HORIZON_H0_2C_3B_1.md`.
- H0.2C.3A adds binary file-backed Radiance RGBE `.hdr`
  decoding with scanline RLE, flat RGBE, X/Y axis orientation and
  cumulative EXPOSURE handling. Its output can feed the existing
  cubemap converter; see `docs/BLACK_HORIZON_H0_2C_3A.md`.
- H0.2C.1 adds `CopyBufferToCubeFaceMipV1`: a HostVisible
  CopySource buffer with populated CPU bytes copies to a Cube with
  CopyDestination usage and tracked CopyDestination state. Each copy
  selects an exact face 0..5 and mip; the buffer offset is 512-byte
  aligned, rowPitchBytes is 256-byte aligned and >= mipWidth*8,
  and the byte range must fit the source buffer. D3D12 uses a placed
  footprint and native subresource index; Vulkan uses
  vkCmdCopyBufferToImage with rowLength measured in texels.
  Source upload memory must remain immutable/in-flight-safe until its
  GPU fence. No implicit transition or CPU stall. GPU tests upload
  12 independent face/mip subresources and read back all six directions
  plus mip1, including after early source BufferHandle retirement.
- H0.2C.2 adds backend-neutral
  `PrepareHdrCubeFromEquirectangular`, consuming already-decoded
  linear RGB32F panorama pixels and returning validated, aligned
  RGBA16F cube staging bytes plus per-subresource offsets/pitches.
  CPU tests verify HDR conversion, orientation, seam handling and
  malformed inputs; GPU tests upload that prepared output and
  read (204,127,51) at every face/mip on both APIs. The engine
  subsequently gained file-backed RGBE decoding in H0.2C.3A and
  the opt-in scene HDR frame graph in H0.2C.3B.1.
  See `docs/BLACK_HORIZON_H0_2C.md`.
- H0.2B adds opt-in `TextureDesc.dimension = TextureDimensionV1::Cube`
  and declared `mipLevels` for native D3D12/Vulkan committed square
  RGBA16_Float cube color images. Default Texture2D/mipLevels=1 preserves
  prior ABI behavior. Cube faces (+X,-X,+Y,-Y,+Z,-Z) are six native
  array layers with per-face/mip render views and a single cube sampling
  view. `BeginTextureCubeFacePass` renders an explicit face/mip using
  a depth target matching that mip extent. The graphics versioned
  layout accepts a **single fragment SampledTextureCube** and
  `BindGraphicsCubeV1` binds it to the declared logical slot, never
  as Texture2D. Cube views/descriptor records are fence-retired.
  Reduced backends refuse Cube/mip descriptors; placed cube aliasing
  remains unsupported, while file-backed Radiance HDRI decoding
  was added later in H0.2C.3A.
  Native GPU tests cover all six face directions, mip1, bad face/mip,
  wrong resource type, and destruction before the GPU fence completes.
  See `docs/BLACK_HORIZON_H0_2B.md` for exact pixel results.
- H0.2A opt-in committed 2D `TextureFormat::RGBA16_Float` render
  targets support graphics pixel output, shader sampling and GPU
  `CopyTextureToBuffer` readback of **8-byte RGBA16 texels**, on native
  D3D12 and Vulkan. Vulkan checks optimal-tiled color attachment /
  sampled image / linear-filter format features; D3D12 checks native
  format-support flags. D3D12 depth views are **texture-owned**, so
  independent HDR and main passes cannot alias one mutable DSV slot.
  No HDR presentation-swapchain color space, exposure system, cubemap,
  mip chain or transient/placed sampled HDR alias path is implied.
  The GPU test reads raw half floats 0x4400/0x3c00/0x3400, then verifies
  explicit test Reinhard mapping (204,127,51) on both APIs. See
  `docs/BLACK_HORIZON_H0_2A.md` for precise evidence.
- H0.1C.2 tests prove binding 3 and exact GPU pixel parity.
  H0.1C.3 tests prove texture bindings 3/7 with light UBO binding 5,
  dual-draw GPU pixel values (72,166,31) and (177,64,27) on both
  native APIs, incomplete-binding refusal, 352 additional recorded
  draws and descriptor page/pool growth without corruption.
  See `docs/BLACK_HORIZON_H0_1C_2.md` and
  `docs/BLACK_HORIZON_H0_1C_3.md` for the scoped evidence.

---
*Initially frozen 2026-11-13 by the Contract Owner under Director Kiacoder; v1.6 is a documentation clarification of the same contract. Files: `engine/rhi/rhi_types.h` (types) · `engine/rhi/rhi_capabilities.{h,cpp}` (registry) · `engine/rhi/rhi_device.{h,cpp}` (device contract + factory) · `engine/rhi/rhi_d3d12.{h,cpp}` (backend #1) · `tests/rhi_capabilities_tests.cpp` + `tests/rhi_d3d12_tests.cpp` (locks).*

## Native interchange lessons and reusable qualification (2026-12-22)

Application-level evidence: resident animation dispatch and raster share the same device/command state with explicit storage-to-vertex transition, per-actor ownership and completed retirement. Normal deformed-vertex readback is not required. This is native Windows ordinary Scene PBR evidence, not a new RHI ABI or a physical Linux graphics claim.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)
