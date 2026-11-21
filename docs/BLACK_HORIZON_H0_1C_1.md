# Horizon One H0.1C.1 — D3D12 Paged Graphics Descriptors

**2026-11-21 milestone follow-up:** The historical H0.1C.1 next step has since completed at H0.1C.2; current next H0.1C.3. See [checkpoint](REPOSITORY_CHECKPOINT_2026-11-21.md). Original milestone measurements are preserved.

**Implemented and verified:** 2026-11-21
**Status:** COMPLETE for this narrowly scoped D3D12 allocator milestone
**Prerequisites:** H0.1A (D3D12 sampled 2D graphics texture), H0.1B (Vulkan sampled 2D graphics texture)
**Scope authority:** [BLACK_HORIZON_V1_SCOPE_CHARTER.md](BLACK_HORIZON_V1_SCOPE_CHARTER.md)

## Why this change exists

The H0.1A D3D12 proof created one shader-visible CBV/SRV/UAV heap **for every sampled image**. Switching heaps at every texture bind and proliferating shader-visible heaps is inappropriate for real materials, sky LUTs and shadows.

H0.1C.1 replaces this architecture without altering the public `PipelineDesc::sampledColorTextureV1` and `IDevice::BindSampledColorTextureV1` ABI.

## Implementation and resource lifetime

- `TextureEntry` now stores a sampled usage flag and its actual D3D12 image, **without a per-texture SRV descriptor heap**. The shader-resource view is generated at bind time into a frame-owned snapshot.
- `D3D12Device` owns `graphicsSampledDescriptorPages_[3]`, one growable collection per existing command allocator ring slot. Each page holds **1,024 GPU-visible SRV slots** in a shared D3D12 CBV/SRV/UAV heap.
- Every `BindSampledColorTextureV1` validates active graphics render pass, sampled pipeline, live color texture and `TextureState::ShaderRead`, then allocates a **new immutable descriptor slot** and writes a D3D12 SRV directly into it.
- In a command list, a shader-visible heap is rebound only when the page changes; each bind (including after page growth) establishes the correct graphics root descriptor table.
- The next `BeginCommandList` waits for its allocator ring slot's prior GPU fence **before resetting that slot's page usage**. Descriptor pages and their backing heaps remain owned by the device across submissions and are reused only after the GPU can no longer consume their old contents.
- Page growth allocates the next heap only on demand. There is no arbitrary one-heap-per-material or 32-texture graphics bind limit; allocation failure is reported rather than pretending a descriptor was bound.
- Texture image destruction still flows through existing `DeferredRetirement` after submission; no live SRV descriptor resource is freed prematurely. Placed/aliased sampled textures remain explicitly unsupported until proper alias lifetime management.
- No legacy vertex ABI, Black-Mesh page format, compute shader binding, resource state contract or Vulkan descriptor system changed.

## Native hardware verification

- D3D12 sampled source red pixel: `217,20,33`; green pixel: `20,217,33`.
- In **one D3D12 command list**, render two different sampled textures on separate triangles: first samples green `20,217`, later samples red `229,13`.
- Between these draws, the test issues **1,040 additional sampled texture binds**, forcing allocation and use of the second 1,024-slot descriptor page. The earlier recorded green draw remains unchanged.
- The test retires the red sampled image and graphics pipeline after `Submit` but before `WaitForValue`, then validates both actual GPU output pixels.
- Negative validation confirms a non-sampled texture and an untextured graphics pipeline cannot be used through the sampled binding API.
- Native D3D12 and Vulkan RHI suites pass in Debug and Release.
- **Full Debug build and CTest:** 57/57 enabled tests passed. **Full Release build and CTest:** 57/57 enabled tests passed. 58 tests registered, one pre-existing disabled Vulkan iGPU test. The complete suite was run after the final H0.1C.1 changes.
- Logs: `build/h0-1c-full-Debug-build.log`, `build/h0-1c-full-Debug-ctest.log`, `build/h0-1c-full-Release-build.log`, `build/h0-1c-full-Release-ctest.log`.
- No commits or pushes. Existing extensive uncommitted Black-Mesh and Black-Horizon work retained without resetting, cleaning, or reformatting unrelated code.

## Deliberate limitations

- This milestone implements **paged D3D12 descriptor allocation**, not a general graphics descriptor schema: there is still one sampled RGBA8 2D image at t0/s0 (D3D12) and set=0/binding=0 (Vulkan).
- The D3D12 paging allocator currently owns its pages until device destruction; it reuses slots fence-safely but does not trim historically allocated pages when demand decreases.
- Each sampled bind still generates an SRV descriptor. Material descriptor tables, multi-texture layouts, persistent bind groups, texture asset uploads, sampled depth, HDR formats, cubemaps and mipmaps remain future work.
- Shader-visible descriptor heaps share a single D3D12 heap slot type. If a future RHI consumer binds additional heaps in the same command list, the allocator must reconcile heap state and rebind affected root tables.

## Next work: H0.1C.2 — resource-binding layout contract

Define a versioned, backend-neutral graphics descriptor layout covering typed sampled textures, samplers, uniform/structured buffers and light/material bind groups, with a capability matrix and strict validation. Implement the first narrow consumer across D3D12 and Vulkan using this contract. After that, H0.2 introduces HDR render targets, sampled cubemaps, mips, and the resources needed to build Sky Atmosphere and real environment IBL.
