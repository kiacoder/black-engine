# Horizon One H0.1C.3 — Multi-resource graphics bindings and uniform-backed lighting

**Date:** 2026-11-21
**Status:** IMPLEMENTED AND VERIFIED on native D3D12 + Vulkan
**Previous:** [H0.1C.2](BLACK_HORIZON_H0_1C_2.md)
**Authority:** [Horizon One scope charter](BLACK_HORIZON_V1_SCOPE_CHARTER.md)

## Goal

Prove that a single graphics draw can consume **two different GPU sampled
textures and one descriptor-backed fragment uniform buffer**, on D3D12 and
Vulkan, without mutating descriptors already captured by earlier draws.

This is foundational RHI infrastructure for future material textures,
sky/environment IBL, and lighting data. **It does not itself render a sun,
skybox, atmosphere or shadows.**

## Contract

- `GraphicsResourceLayoutV1` continues to be version 1. The new
  `IsGraphicsTextureLightLayoutV1` validator accepts a **precise three
  binding** subset: 2 × fragment `SampledTexture2D` and 1 × fragment
  `UniformBuffer`, any declaration order, distinct logical slots 0–15.
- One-fragment-Texture2D layouts remain supported as before.
- `IDevice::BindGraphicsUniformBufferV1(command,binding,buffer)` is added
  alongside `BindGraphicsTexture2DV1`. The uniform buffer must be
  HostVisible, carry `BufferUsage::Uniform`, and have at least 256 bytes
  (D3D12 CBV alignment, shared native-test contract).
- For the three-resource pipeline, bindings accumulate on the CPU and
  must all be valid **before the draw is recorded**. A missing/invalid
  uniform or texture refuses the draw, setting `LastError()` instead of
  recording a native command with uninitialized descriptors.
- The physical shader binding mapping is stable:
  `SampledTexture2D N` -> D3D12 `tN/sN`, Vulkan
  `set=0,binding=N` combined sampler.
  `UniformBuffer N` -> D3D12 `bN`, Vulkan
  `set=0,binding=N` uniform-buffer descriptor.
- The existing legacy single-texture contract and shader/register ABI
  remain available and unchanged; unsupported backends fail closed.

## D3D12 implementation

- The graphics root signature creates one SRV descriptor table per declared
  texture, one CBV descriptor table for the uniform, and two static
  linear-clamp samplers. The tables follow the existing legacy constant
  slots without overlapping them.
- When a draw is encoded, it validates all three live resources, allocates
  **three contiguous descriptors from the same shader-visible heap**,
  writes two SRVs and a CBV into a unique snapshot, binds that heap, and
  sets the three root descriptor tables. Previously recorded draws retain
  their own descriptors.
- The shared page allocator supports **range allocation** in its existing
  1,024-slot per-command-allocator pages; it advances to the next page
  if a three-slot snapshot would cross the current page boundary.
  Pages only recycle after the owning command allocator's fence completes.

## Vulkan implementation

- The pipeline creates a descriptor set layout with **two combined image
  samplers and one uniform-buffer binding** and uses the existing
  pipeline-owned sampler.
- Pool allocation sizes both descriptor kinds; immutable sets are paged in
  32-set blocks and recycled only when their associated frame-slot
  fence is complete.
- Every draw creates a new descriptor-set snapshot with two
  `VkDescriptorImageInfo` and one `VkDescriptorBufferInfo`, and binds
  it before `vkCmdDrawIndexed`/instanced drawing.
- Image, buffer, descriptor pool, set layout, sampler and pipeline
  retirement respect existing fence-tagged lifetime management.

## Verified GPU tests

HLSL and GLSL fixture shaders use **texture A binding 3**, **uniform buffer
binding 5**, and **texture B binding 7**. Two offscreen RGBA8 images are
filled with distinct green/red colors; two 256-byte GPU uniform buffers
provide swapped mixing weights. Tests create and run the same layout on
D3D12 and Vulkan.

| Image region | Expected weights | D3D12 GPU pixels | Vulkan GPU pixels |
| --- | --- | --- | --- |
| Left triangle | 75% green image + 25% red image | **(72,166,31)** | **(72,166,31)** |
| Right triangle | 25% green image + 75% red image | **(177,64,27)** | **(177,64,27)** |

Additional checks:
- Texture bind at the uniform slot is rejected.
- Uniform bind at the texture slot is rejected.
- A vertex buffer is rejected as a uniform buffer.
- An incomplete multi-resource layout refuses to draw.
- **352 additional multi-resource draws** alternate uniform buffers before
  the final right draw, forcing >1,024 D3D12 graphics descriptors and
  >32 Vulkan descriptor sets without corrupting earlier output.
- In-flight sampled-image/uniform retirement after submission but before
  fence completion leaves the already-recorded output intact.
- Existing single-texture binding tests and prior GPU readback proofs
  continue to pass.

Full engine **Debug build + CTest** and **Release build + CTest**:
**57/57 enabled tests passed** in both configurations, 58 registered in
each, one pre-existing disabled Vulkan-iGPU test. Zero enabled failures.

Logs on THINKCOCO (ignored build products):
`build/h0-1c3-full-Debug-build.log`,
`build/h0-1c3-full-Debug-ctest.log`,
`build/h0-1c3-full-Release-build.log`, and
`build/h0-1c3-full-Release-ctest.log`.

## Important limitations

- Exactly **two RGBA8 sampled 2D images plus one HostVisible uniform buffer**
  is supported by this new three-resource layout. It is **not** a general
  bindless descriptor model, large variable-length binding table, or
  arbitrary struct/texture/light-array binding scheme.
- Uniform contents must not be updated by the CPU while a GPU draw can
  still read them. Immutable per-draw descriptor snapshots protect the
  binding references, **not concurrent writes to the buffer's bytes**.
- Color texture upload/import, independent sampler states, HDR targets,
  cube maps, mips, depth-comparison textures, multiple material instances,
  and clustered light lists are future milestones.
- These shaders deliberately mix two source colors. This validates GPU
  resource binding, **not physically based or finished scene lighting**.
- Existing Black-Mesh v1 page residency/culling/streaming code was not
  changed by this milestone.

## Immediate next engineering work: H0.2

**H0.2A — HDR floating-point image path:** create/sample `RGBA16_Float`
where supported, render into HDR targets, verify linear floating-point
radiance and controlled tone mapping with D3D12/Vulkan GPU pixel tests.
**H0.2B — cubemap and mip sampling:** add explicit image dimension/layer
contract, 6-face cubemap sampling, mip/roughness paths, and runtime
format/sampler capability checks. Those make actual sky radiance and
environment IBL feasible, but do not by themselves implement atmospheric
scattering or skylight convolution.

**No commit, push, reset, clean or destructive Git action** was performed
as part of H0.1C.3.
