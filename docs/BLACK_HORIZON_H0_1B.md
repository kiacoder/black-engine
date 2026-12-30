# Horizon One H0.1B — Vulkan Graphics Sampled Texture Descriptors

**Build note.** Generated header paths below describe the original build. See the [shader synchronization policy](SHADER_SYNC_POLICY.md) for current inputs and generated outputs.

**Historical milestone.** The [November 21 checkpoint](REPOSITORY_CHECKPOINT_2026-11-21.md) was followed by [H0.1C.3](BLACK_HORIZON_H0_1C_3.md). See [current status](CURRENT_STATUS.md) for later work.

**Date:** 2026-11-21
**Status:** Implemented and hardware-verified (D3D12 + Vulkan).
**Parent:** [BLACK_HORIZON_V1_SCOPE_CHARTER.md](BLACK_HORIZON_V1_SCOPE_CHARTER.md)
**Predecessor:** [BLACK_HORIZON_H0_1A.md](BLACK_HORIZON_H0_1A.md)

## Goal

Make the opt-in graphics `PipelineDesc::sampledColorTextureV1` and
`IDevice::BindSampledColorTextureV1` contract work on Vulkan, with the same
GPU pixels as the existing D3D12 implementation and without destabilizing
existing unlit or Black-Mesh rendering paths.

## Implementation

- Added build-time-compiled `kSampledPixelGlsl` with canonical-source
  registration in `engine/rhi/rhi_vulkan.cpp`. New GLSL/SPIR-V files:
  `engine/shaders/black_horizon_sampled.frag`,
  `engine/shaders/black_horizon_sampled_frag.spv`, and
  `engine/shaders/generated/black_horizon_sampled_frag.h`.
- Graphics pipeline creates a Vulkan descriptor set layout for **set 0,
  binding 0**, type `VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER` and
  fragment visibility; also creates a pipeline-owned **linear-clamp VkSampler**.
  The existing 64-byte WVP push-constant ABI remains unchanged.
- `BindSampledColorTextureV1` validates active render pass, graphics
  pipeline capability, live color texture, `TextureUsage::Sampled` and
  tracked `TextureState::ShaderRead`. It writes a combined image-sampler
  descriptor and binds set 0 for the current graphics pipeline.
- **Descriptor lifetime:** Every graphics bind gets a distinct immutable
  descriptor-set snapshot. Per-frame-slot descriptor vectors/cursors are
  recycled only after that slot's GPU fence is proven complete at
  `BeginCommandList`. Descriptor pool pages allocate 32 sets each;
  multiple pages are supported. Pipeline retirement queues descriptor pools,
  sampler, descriptor-set layout and Vulkan graphics pipeline behind
  completed fence synchronization. Sampled image destruction is also deferred.
- H0.1B covers **committed sampled RGBA8 2D render targets only**.
  Aliased/placed sampled images explicitly fail closed, matching H0.1A;
  depth comparison, cubemaps, mip chains, asset upload, pooled D3D12 heap
  allocation and production renderer material usage remain future gates.

## GPU verification

- Native Vulkan and D3D12 two-color GPU readback results agree:
  red image **(217, 20, 33)**; green image **(20, 217, 33)**.
- Additional Vulkan **two draws in one command buffer**:
  left triangle sampled green **(20, 217)**, right triangle sampled red
  **(229, 13)**. No descriptor overwrite between draws.
- Vulkan test deliberately binds **40 more snapshots** between the two
  draws, forcing descriptor page growth beyond the first page while
  preserving the first draw's set.
- The test destroys the second texture and sampled graphics pipeline
  **after Submit but before WaitForValue**; completed GPU pixels remain
  correct, testing fence-safe deferred retirement of image, descriptor
  pools, pipeline layout and sampler.
- Negative tests reject a texture lacking Sampled usage and reject
  `BindSampledColorTextureV1` when an untextured pipeline is bound.
- Focused native `rhi_d3d12` and `rhi_vulkan` tests pass in Debug and
  Release.
- **Full Debug and Release builds passed**, and the full CTest suite after
  the final stress-test edits is **57/57 enabled tests passed** per config,
  58 registered, one intentionally disabled Vulkan iGPU test.
  Logs: `build/h0-1b-full-*-{build,ctest}.log`,
  `build/h0-1b-final-*-ctest.log`, and
  `build/h0-1b-stress-*-build.log`.

## Known limits and next work

This is a deliberately narrow **cross-backend binding proof**, not a
production-ready descriptor allocator and not visible sky rendering.
D3D12 currently uses a shader-visible **one-texture heap per sampled
image**. We should replace that with a proper pooled, persistent,
fence-safe graphics descriptor allocator before material/HDR systems.
Vulkan set allocation is per-pipeline and paged but not yet generalized
to arbitrary textures, uniforms or samplers.

**H0.1C next:** Design the general graphics resource-binding ABI and
descriptor allocator (including D3D12 heap pooling and Vulkan binding
schema); then introduce sampled HDR textures/cubemaps and the shader
parameter block system necessary for sky/IBL/shadows. Keep all new
capabilities opt-in, with D3D12/Vulkan CPU+GPU tests and unchanged
Black-Mesh regression behavior.

No commits/pushes/resets/cleans or changes to Black-Mesh internals.
