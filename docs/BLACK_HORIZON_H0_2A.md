# Horizon One H0.2A — HDR floating-point render targets and sampling

**Date:** 2026-11-21
**Status:** Implemented and hardware-verified for opt-in, committed single-mip 2D RGBA16_Float textures on D3D12 and Vulkan
**Prior:** [H0.1C.3 multi-resource bindings](BLACK_HORIZON_H0_1C_3.md)
**Next:** H0.2B cube textures and mip-chain sampling
**Authority:** [Black-Horizon v1 scope charter](BLACK_HORIZON_V1_SCOPE_CHARTER.md)

## What was implemented

Black Engine now renders and samples actual HDR GPU textures through both
native backends. **RGBA16_Float** was already enumerated in
`TextureFormat`, but was previously rejected by the color render target
resource path. H0.2A implements and tests this path without altering the
existing RGBA8 swapchain format or making claims about completed sky/IBL.

- **D3D12:** Native `DXGI_FORMAT_R16G16B16A16_FLOAT` committed render
  targets, render-target view and shader-resource view, plus format support
  checks using `D3D12_FEATURE_FORMAT_SUPPORT`. SRV descriptors now use
  the actual texture format, rather than an RGBA8 literal. D3D12
  `CopyTextureToBuffer` correctly handles **8-byte RGBA16 texels** with
  a 256-byte-aligned row pitch and a 512-byte-aligned offset.
- **Vulkan:** Native `VK_FORMAT_R16G16B16A16_SFLOAT` images and views,
  actual fragment sampling and dynamically selected graphics pipeline
  color-attachment formats. A format-feature query checks optimal-tiled
  color attachment and, when sampling is requested, sampled-image and
  linear-filter capability. GPU copy-to-buffer now uses the correct
  8-byte texel row pitch. HDR images cannot be passed to the RGBA8
  swapchain-copy operation.
- **Per-texture depth-view fix:** The HDR test exposed an existing D3D12
  bug: the backend previously reused a single mutable DSV descriptor for
  distinct depth textures. Creating a separate HDR depth target silently
  redirected later swapchain draws. D3D12 now allocates/uses a
  **texture-owned DSV heap**, including the pre-existing placed texture
  path, so independent passes do not overwrite one another's depth views.
- Existing `PipelineDesc`, `TextureDesc`, source state transitions,
  `BindSampledColorTextureV1` and graphics descriptor ABI remain
  compatible. No Black-Mesh streaming/geometry hierarchy changes.

## Precise GPU proof

The HDR pixel shader writes `float4(4.0, 1.0, 0.25, 1.0)` **into a
64×64 RGBA16_Float offscreen attachment** during a real indexed draw.
A GPU copy writes raw 8-byte-per-pixel values to a host-readable
fence-synchronized readback buffer.

| Check | D3D12 | Vulkan |
| --- | --- | --- |
| Raw R=4.0 half-float | `0x4400` | `0x4400` |
| Raw G=1.0 half-float | `0x3c00` | `0x3c00` |
| Raw B=0.25 half-float | `0x3400` | `0x3400` |
| Raw A=1.0 half-float | `0x3c00` | `0x3c00` |
| Tone-mapped RGBA8 swapchain pixel | **(204,127,51)** | **(204,127,51)** |

The second graphics pass samples this HDR texture through the standard
sampled-image binding, applies a deliberately simple linear Reinhard
curve `mapped = radiance / (1 + radiance)`, and writes RGBA8.

**This is a real HDR render→copy→sample→tone-map pipeline.** A value of
4.0 in a floating-point render target is unambiguously beyond the
ordinary normalized 8-bit range. The raw half-float oracle is used to
exclude the possibility that a fixed 8-bit shader color caused the
tonemapped pixel.

## Test evidence

- Focused native D3D12/Vulkan tests pass in Debug and Release.
- Complete **Debug build + CTest**: 57 of 57 enabled tests passed.
- Complete **Release build + CTest**: 57 of 57 enabled tests passed.
- 58 registered, 1 pre-existing Vulkan iGPU test disabled, 0 enabled
  failures in either configuration. Black-Mesh tests remain passing.
- The initial D3D12 HDR test correctly failed with a black display
  pixel and subsequent depth regressions; fixing per-texture DSV
  ownership restored the HDR test and all other tests. **Do not remove
  the independent-depth-target regression scenario.**
- Logs (ignored build outputs):
  `build/h0-2a-focused-Debug-build.log`,
  `build/h0-2a-focused-Release-build.log`,
  `build/h0-2a-full-Debug-build.log`,
  `build/h0-2a-full-Debug-ctest.log`,
  `build/h0-2a-full-Release-build.log`,
  `build/h0-2a-full-Release-ctest.log`.

## Deliberate limitations

- The implemented path supports **single-mip, committed 2D**
  RGBA16_Float color attachments and sampled textures on native
  D3D12/Vulkan. Frame-graph transient aliasing and placed HDR
  allocations remain a separate validation gate.
- Only a **test-fixture Reinhard mapping into an 8-bit swapchain**
  exists. This is not the integrated engine exposure, filmic operator,
  display sRGB transform, HDR10 presentation, color-grading stack,
  temporal exposure, bloom or artistic tuning pipeline.
- No cube arrays, mip-chain prefiltering, atmosphere LUT integration,
  procedural sky, actual sun radiance or skylight IBL are introduced.
  Shader-resource bindings currently remain constrained to the
  specific single-texture and two-texture+uniform layouts tested in
  H0.1C.
- Format feature query is performed where native API support must be
  proven; no assumption that all GPUs support this format in every
  usage/memory/layout combination.
- H0.2A is **GPU infrastructure**, not final lighting or visual quality.

## Next task: H0.2B

Define a versioned GPU **TextureDimension** and mip/layer contract;
introduce native cube map image/view support on both D3D12 and Vulkan,
including 6 faces, explicit format support, face upload/render path,
GPU sampling from multiple directions and roughness-selected mip tests.
Verify per-face pixel values and mip LOD with independent GPU
readback on both backends, then connect environmental radiance to
the Black-Horizon PBR shader. Atmosphere LUT generation and sky lighting
come later, after correct cube/HDR resources exist.

## Reference documentation (checked 2026-11-21)

- Microsoft Direct3D format feature support:
  https://learn.microsoft.com/en-us/windows/desktop/direct3ddxgi/hardware-support-for-direct3d-12-1-formats
- Microsoft DirectXTK12 HDR rendering:
  https://github.com/microsoft/DirectXTK12/wiki/Using-HDR-rendering
- Khronos Vulkan format features:
  https://docs.vulkan.org/spec/latest/chapters/formats.html
- D3D12 image state transitions:
  https://learn.microsoft.com/en-us/windows/win32/api/d3d12/ne-d3d12-d3d12_resource_states

No Git commit/push/reset/clean was performed. This milestone is local,
on top of the previously pushed commit `5703dda` and the uncommitted
H0.1C.3 work.
