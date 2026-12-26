# Black Engine Frame-Graph Contract — v0.3

## Optional pass scheduling (BE-039, 2026-12-26)

Passes remain required by default. Declare a conditional pass as OptionalEnabled or OptionalDisabled; SetOptionalPassEnabled changes the graph before compilation, so the compiler recomputes dependencies, alias lifetimes, allocations and barriers using only active passes. Declaration handles and diagnostic names remain stable; toggle state participates in schedule cache equality. Disabled passes do not initialize outputs. An active consumer without another producer, or an active explicit dependency on a disabled pass, is rejected with a named diagnostic.

FrameGraphExecution::SkipPass acknowledges a compiled-disabled pass without GPU work. An explicitly optional enabled pass may skip its body at runtime only if it is read-only/non-present and has no active explicit dependents. It still executes the compiled barriers so subsequent resource state and alias lifetimes stay valid; it does not start a GPU/CPU timing scope. Optional writes must instead be disabled before compilation. Complete and out-of-order errors identify the expected or unfinished pass by name; required work cannot silently vanish. Existing renderer conditional pass construction remains supported and no native barrier or submission semantics are relaxed.

## External research pointer (2026-12-21, non-normative)

The [RDG/Frostbite comparison](research/UNREAL_59_ENGINE_LESSONS_2026-12-21.md) proposes graph evidence and an aliasing-off reference case, not a change to this contract or an async-compute support claim.


## Native sky background trace (2026-12-20)

The optional bake replaces the original atmosphere background draw inside the existing HDR scene pass before opaque geometry. It keeps RGB-only sky coverage when native weather composition uses alpha, and does not add a FrameGraph pass or vendor-specific ownership contract. Atmosphere inputs still feed geometry.

[Project Horizon cumulus guide](PROJECT_HORIZON_CUMULUS_SKY.md)

> **2026-11-29 implementation reconciliation:** Normative contract remains unchanged. Earlier live-state notes below are historical. Native HDR Scene/depth weather composition has since been integrated; preserve resource ownership, transitions and fence lifetime contracts. No claim of full multi-queue production support. [Current status](CURRENT_STATUS.md).

> **2026-11-23 live-state note:** This is the normative FrameGraph contract, NOT the current test ledger. See [CURRENT_STATUS](CURRENT_STATUS.md) for uncommitted H3.6A.1 weather. Scene-depth HDR composition for modular layered fog/clouds is an **approved design, not implemented provider architecture** ([ADR](BLACK_HORIZON_MODULAR_WEATHER_ARCHITECTURE.md)); preserve FrameGraph ownership and resource-lifetime semantics.


**2026-11-23 continuation:** the accepted H3.2/H3.3/H3.4 atmosphere passes are still standalone RHI proofs; the immediate next task is real Renderer/FrameGraph ownership and scheduling. See [REPOSITORY_CHECKPOINT_2026-11-23.md](REPOSITORY_CHECKPOINT_2026-11-23.md).

**2026-11-21 scope note:** Native D3D12/Vulkan H0.1C.3 multi-resource bindings, H0.2A floating-point HDR render/sample and H0.2B six-face/mip HDR Cube sampling and H0.2C.1/.2 CPU-authored RGBA16F cube upload/equirectangular conversion and H0.2C.3A disk-backed RGBE .hdr decoding are **RHI + CPU asset capabilities**, not proof that the Frame Graph supports integrated HDR scene exposure, atmosphere LUTs, IBL convolution or shadow-pass orchestration. Those multipass resources/transitions remain Horizon One roadmap gates. See [checkpoint](REPOSITORY_CHECKPOINT_2026-11-21.md).

> Snapshot: 2026-11-15. CPU compilation, a compiled-pass executor, native D3D12/Vulkan transitions, physical texture-memory aliasing, and a fence-aware three-slot allocator are implemented. The renderer still uses a narrow scene→offscreen→copy graph; sampled post-process and multi-queue execution remain open.

## 2026-11-21 H1.0B UV/sRGB/material integration boundary

The RHI accepts an opt-in native UV0 vertex stream (float2 slot 3),
committed RGBA8_SRGB textures, and explicit HostVisible
`CopyBufferToTexture2DV1` image upload. D3D12 and Vulkan component
tests verify UV-aware GGX, hardware sRGB decode and exact RGBA8
upload/copyback. Immutable MaterialAssetV1 objects attach to MeshData.

H1.0B.4–B.6 connect supported classic-mesh MaterialAssets to the
native HDR renderer: scene reconciliation uploads UV0, resolves a
weak-owner texture/256-byte UBO cache, generates/uploads the complete
base-color mip chain, selects authored independent U/V Clamp/Repeat
samplers, and binds the material for the GGX scene draw before the
existing HDR tone-map pass. The zero-weight black Cube remains only a
temporary typed-layout placeholder; it is not filtered IBL.

D3D12 and Vulkan end-to-end renderer readbacks are exact against the
CPU oracle: base material (105,52,44), Repeat/Repeat (96,162,61), with
native explicit LOD1 proof (17,203,91). See [H1.0B](BLACK_HORIZON_H1_0B.md).

## 2026-11-21 H1.0A textured material integration boundary

The H1.0A textured GGX direct-light shader is independently proven on
real native D3D12/Vulkan GPUs using a sampled material Texture2D,
normal-matrix vertex stream, 256-byte material/light UBO and HDR Cube.
The RHI test renders the BRDF output into `RGBA16_Float`, transitions
it to `ShaderRead`, executes a second per-pixel sampled tone-map pass
and compares the swapchain pixels against the existing CPU
`EvaluateDirect` BRDF oracle. Seven material scenarios match on both
backends; 62/62 enabled whole-engine tests pass in Debug and Release.

**Important:** This test uses an explicit RHI two-pass command sequence;
it does *not* mean the H1.0A shader is wired to production
`Renderer::Render` scene MaterialAssets or to a FrameGraph PBR pass.
The renderer's previous opt-in HDR scene graph remains working, but
production UV/sRGB/material-object integration is **H1.0B**.
See [H1.0A proof](BLACK_HORIZON_H1_0A.md).

## 2026-11-21 HDR scene graph addendum (H0.2C.3B.1)

The native D3D12/Vulkan Renderer now supports `BLACK_ENGINE_HDR_SCENE=1`:
a real `RGBA16_Float` offscreen scene attachment in the existing
three-slot fence-safe transient heap pool, followed by a compiled
`ShaderRead` transition and a **sampled full-screen tone-map pass**
into the RGBA8 swapchain. `BLACK_ENGINE_HDR_EXPOSURE` sets a
validated fixed exposure (0.01..32), and the current diagnostic
operator is per-pixel linear Reinhard `x/(1+x)`. This is **not** a
finished filmic color pipeline or physically based lighting.

Placed HDR sampled texture support was verified on both native
backends, including after resize. The compiler's texture alias
compatibility now compares dimension/mip count, and invalid texture
shapes fail at resource creation. Two dedicated real Renderer
tests read both foreground and background pixels at two sizes on
D3D12 and Vulkan, with exact color parity. Full Debug and
Release regressions: **61/61 enabled tests passed** in each config
(62 registered, one pre-existing disabled iGPU Vulkan test).
See [H0.2C.3B.1](BLACK_HORIZON_H0_2C_3B_1.md).

The older v0.3 text below is the historical baseline. In particular
its statements that the renderer *only* supports the RGBA8 direct
copy path are superseded **when the opt-in HDR path is enabled**.
The default RGBA8 direct-copy frame graph remains unchanged.

## 1. Purpose

A frame is a directed acyclic graph of passes. Passes declare resource uses; the compiler derives hazard dependencies, stable execution order, abstract access transitions, inclusive resource lifetimes, and compatible transient alias-slot plans. FrameGraphExecution consumes the compiled schedule and owns transition/alias-barrier ordering; renderer pass bodies remain supplied by the caller.

## 2. Resource model

- v0.3 resources are 2D textures described by the platform-neutral RHI TextureDesc.
- A resource is imported (contents/state exist before this graph) or graph-produced. Imported resources must declare their known initial usage.
- Transient resources may share a planned alias slot only when descriptors are exactly compatible and inclusive scheduled lifetimes do not overlap.
- Imported, persistent, and unused resources do not receive transient alias slots.
- Subresources, buffer resources, multi-queue ownership, and general external image imports remain out of scope.
- The renderer imports the swap-chain destination as an abstract graph resource; native acquire/transition/present work remains inside CopyTextureToSwapChain.

## 3. Pass declarations

Each pass has a unique name, zero or more resource uses, and optional explicit predecessor passes. A pass may declare a given resource once (no subresource ranges in v0.3).

| Usage | Access |
|---|---|
| ColorAttachmentWrite, DepthAttachmentWrite, StorageWrite, CopyDestination | Write |
| ShaderRead, StorageRead, CopySource, Present | Read |

The compiler validates attachment, sampled, and storage uses against declared texture usage flags. Copy and presentation compatibility remains executor/API validation because the v1 RHI texture flags do not encode all those constraints.

Transient resources must be written before any read. Read/write hazards are inferred in declaration order: a read depends on the latest writer; a write depends on the latest writer and all readers since that writer. Explicit dependencies add edges. Cycles, invalid handles, duplicate uses, and read-before-write are compile errors.

## 4. Compilation outputs

- Stable topological order; independent passes retain declaration order.
- Abstract access-transition records, including first use and write-after-write.
- Inclusive first/last scheduled use for every resource.
- Greedy alias-slot assignment for exact-compatible, non-overlapping resources.
- An explicit aliasing-plan event when a slot changes owner.

These are compiler outputs. Each compiled resource plan preserves whether the resource is imported. Before executing a pass, FrameGraphExecution validates that the runtime handle table has exactly one entry per compiled resource and that every used engine-owned resource has a concrete TextureHandle. A null handle is allowed only for an imported API-owned resource (for example, the swap-chain image); a missing transient/owned handle is an execution error, never a silently skipped transition. The CPU-only ValidateFrameGraphResourceBindings helper locks this rule in tests. FrameGraphExecution then applies each transition/alias event in compiled order; native backends provide the physical allocation and synchronization proof.

## 5. Backend-neutral RHI state contract

rhi::TextureState represents the intended state of one whole texture:

| RHI state | Meaning |
|---|---|
| Undefined | New/discardable contents; Vulkan old layout is UNDEFINED, D3D12 starts from COMMON |
| ColorAttachment | Color render-target write |
| DepthAttachment | Depth/stencil attachment access |
| ShaderRead | Shader sampling/read access |
| Storage | Shader storage read/write access |
| CopySource | Transfer/copy source |
| CopyDestination | Transfer/copy destination |
| Present | Presentation state (swap-chain-specific) |

IDevice::TransitionTexture(commandList, texture, after) transitions from the backend's tracked current state to after. It is a no-op when already in that state. The API deliberately does not accept a caller-invented before state; the backend owns the authoritative native state and emits the correct old-state/layout. Backends without a real implementation return false.

GetTextureMemoryRequirements(desc, out) reports native size/alignment. Vulkan also reports memoryTypeBits and dedicatedAllocationRequired via VkMemoryDedicatedRequirements; D3D12 reports GetResourceAllocationInfo size/alignment. Dedicated-only resources are not aliasable.

## 6. Native execution implemented in v0.3

### D3D12

- TransitionTexture emits D3D12_RESOURCE_BARRIER_TYPE_TRANSITION for state changes and a UAV barrier for same-state storage write ordering.
- RGBA8 offscreen targets are created as native render-target resources with RTV descriptors.
- BeginTextureRenderPass binds/clears the offscreen RTV and depth target.
- CopyTextureToSwapChain validates extent/format, transitions the current backbuffer PRESENT → COPY_DEST → PRESENT, and records CopyResource.
- Texture destruction uses the existing fence-tagged retirement path.
- CreateTextureHeap allocates an ID3D12Heap; CreatePlacedTexture uses CreatePlacedResource at a requirements-validated offset.
- AliasingBarrier emits D3D12_RESOURCE_BARRIER_TYPE_ALIASING and resets the new occupant's tracked state before its first-use transition.
- Heap destruction is rejected while any placed texture handle remains live; textures are retired before the heap at the same submission fence.

### Vulkan

- TransitionTexture emits VkImageMemoryBarrier with state-specific image layout, access mask, and pipeline stages (including UNDEFINED → COLOR_ATTACHMENT, COLOR_ATTACHMENT → TRANSFER_SRC, and depth attachment).
- RGBA8 offscreen images use COLOR_ATTACHMENT and TRANSFER_SRC usage; image memory size/alignment/type bits and dedicated-allocation requirements come from vkGetImageMemoryRequirements2.
- BeginTextureRenderPass uses dynamic rendering with the offscreen color view and depth view.
- CopyTextureToSwapChain acquires a swap-chain image, transitions it to TRANSFER_DST, copies the offscreen image, and transitions to PRESENT. The submission waits on the acquire semaphore at TRANSFER/COLOR_ATTACHMENT stages and signals the present semaphore.
- Same-layout write-after-write transitions still emit a Vulkan memory dependency (e.g. consecutive frames reusing the depth attachment). CompletedValue polls native fence status; it does not equate the oldest submitted serial with completed work.
- CreateTextureHeap allocates one shared VkDeviceMemory allocation from the intersected compatible memory-type mask. CreatePlacedTexture creates VK_IMAGE_CREATE_ALIAS_BIT images and binds them at validated aligned offsets; dedicated-only images are rejected.
- AliasingBarrier emits a global memory dependency from prior writes to subsequent memory reads/writes and resets the new image's tracked layout to UNDEFINED before its first-use transition.
- Destroying a heap with live placed images is refused; image/view retirement is queued before the backing memory retirement.

### Other backends

D3D11, D3D9, OpenGL, WebGL 1/2, and WebGPU retain their existing direct-to-swap-chain path. The new offscreen/barrier methods default to unsupported; they do not fake native guarantees. BLACK_ENGINE_FRAME_GRAPH=0 selects the direct path for controlled A/B benchmarking.

## 7. Renderer integration and transient allocation

The D3D12/Vulkan renderer now executes a concrete two-pass graph:

1. scene: draw the scene into an offscreen RGBA8 color target plus depth.
2. composite-copy: transition the color target to COPY_SOURCE and copy it to the swap chain.

The current composite is a native image copy, not a sampled full-screen post-process shader. The graph is compiled and FrameGraphExecution owns topological pass order and barrier application. The renderer currently supplies two pass bodies (scene and copy-composite); the executor itself accepts any compiled pass schedule and resource-handle map.

TransientTextureAllocator owns a three-slot color-target ring. Each slot consists of a native texture heap plus a placed image at offset zero. It queries backend-native size/alignment/type requirements, records each slot's last submission fence, and waits for that fence before returning the slot for reuse. It allows only one outstanding acquired slot lease, and supports explicit cancellation if a frame fails before Submit. Destruction is deferred by backend fence-tagged retirement.

At 1280×720 RGBA8 on the RTX 4060 laptop:
- Native requirement per image: 3,932,160 bytes (3.75 MiB).
- Three-slot pool requirement total: 11,796,480 bytes (11.25 MiB).
- D3D12 alignment: 65,536 bytes.
- Vulkan alignment: 1,024 bytes.

The three frame slots are three separate native heap allocations, so this pool is not itself an intra-frame memory-saving alias group. Physical aliasing is separately proven by a backend integration test: two distinct images share the same heap offset, the compiler assigns them one alias slot because their inclusive lifetimes do not overlap, FrameGraphExecution issues the native alias barrier, and pixels from the second occupant are verified on D3D12 and Vulkan. The renderer's current scene/copy graph has only one transient color image, so it does not yet produce an intra-frame VRAM reduction.

## 8. Pixel and performance verification

- D3D12 and Vulkan RHI tests render a reference triangle into the offscreen target, copy it to the swap chain, read back pixels, and assert the expected centroid and clear-corner colors. Both pass.
- Renderer integration uses the offscreen graph on D3D12/Vulkan; D3D11/OpenGL direct fallbacks remain covered.
- Fresh Debug and Release CTest on 2026-11-16: 39 registered, 38 enabled passed, zero failed, one documented Intel Vulkan-iGPU test disabled. The detailed current snapshot is in CURRENT_STATUS.md.
- Final Release paired A/B logs: docs/benchmarks/2026-11-15-final-paired-d3d12.jsonl and docs/benchmarks/2026-11-15-final-paired-vulkan.jsonl. Each backend/mode has 3 alternating pairs, 120 warmup + 600 measured frames/run, 20k shared-static instances, 1280×720, VSync off. The harness records CPU p50/p95/p99 plus unique completed native GPU timestamp p50/p95/p99.
- Average of the three run-level p50s: D3D12 CPU direct 0.6063 ms vs graph 0.5883 ms (−3.0%); GPU direct 0.1163 ms vs graph 0.1250 ms (+7.5%). Vulkan CPU direct 0.6640 ms vs graph 0.6457 ms (−2.8%); GPU direct 0.2780 ms vs graph 0.2867 ms (+3.1%). CPU differences are within run-to-run noise; graph GPU time is slower in this workload. No performance win is claimed.
- DXGI process VRAM averages were 20.8 MiB for both D3D12 modes and 20.4 MiB for both Vulkan modes. Graph mode allocates 11,796,480 bytes across its three transient slots; the coarse process sample shows no measurable VRAM delta. Do not infer total-adapter usage or VRAM savings from this.
- Native timestamp query checks pass on RTX 4060: D3D12 18,432 ns and Vulkan 23,040 ns for the recorded alias-render command interval. GPU timestamps are elapsed GPU time, not utilization.
- At the November 2026 checkpoint, fresh WebGL2/WebGL1/WebGPU browser pixel checks passed after rebuild; the WebGPU verifier drove the harness-owned instance/device and reported zero device errors.
- Current browser evidence: [Browser workflow run 51797577059](https://github.com/kiacoder/black-engine/actions/runs/51797577059) at main commit e1d3afd (2026-12-25) passed all seven jobs: Emscripten 4.0.9 and 7.0.0 compiled, linked and validated WebGL 1, WebGL 2 and WebGPU; all four hosted WebGL smoke lanes passed. Hosted WebGPU runtime was NOT RUN on the three WebGPU lanes because no adapter was available. The exact CI-built WebGPU artifacts (4.0.9: 17853381274; 7.0.0: 17853226533) passed all eight strict local Chrome scenarios on THINKCOCO after manifest and hash verification, with zero device errors. See [platform build evidence](PLATFORM_BUILD.md#experimental-browser-preview). These are experimental sample-preview results, not native renderer or full scene parity. Browser previews retain their direct path; this is not FrameGraph offscreen/alias execution evidence.

## 9. Remaining gates

1. Add sampled-image descriptors and a real geometry → post-process shader → composite pass so the renderer exercises multi-resource graph lifetimes and alias reuse in a production path.
2. Add render-pass merging and multi-queue/async-compute scheduling with explicit queue ownership and cross-queue fences.
3. Broaden native alias/timestamp verification to AMD, Linux Vulkan, and additional NVIDIA/Intel devices.
4. Keep GL/WebGL/WebGPU/D3D11/D3D9 honest: implement actual mappings or report unsupported.
5. Black-Mesh compute, storage buffers, direct/indirect dispatch, buffer transitions/copies/readback, and fixed-count indexed-indirect draw are implemented at the RHI layer in RHI v2.2 on D3D12/Vulkan. They are not Frame Graph v0.3 features. The design-only Frame Graph v0.4 work is narrower: typed buffer resources, read/write/indirect/transfer declarations, hazard inference, compiled state transitions, buffer lifetimes/aliasing, and compute-pass scheduling. The proposal and rationale remain in [research/black-mesh-rhi-compute-contract-proposal.md](../research/black-mesh-rhi-compute-contract-proposal.md); graph implementation awaits a separate contract amendment.

## 10. Explicit non-goals

No render-pass merging, multi-queue scheduling, async compute, DMA copy queue, sampled post-process shader, or measured VRAM savings are claimed by v0.3.

## Native interchange lessons and reusable qualification (2026-12-22)

Batch 9/10 application evidence exercises persistent skin resources, invalid-frame completion bookkeeping, same-owner independent actors, explicit bounds and shadow invalidation, and edit-time mesh replacement. Preserve immutable source owner and fence-safe retirement. This does not close advanced GI/temporal or physical Linux graphics contracts.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)
