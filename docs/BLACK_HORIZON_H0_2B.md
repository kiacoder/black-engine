# Horizon One H0.2B — Native HDR Cubemaps, Six Faces, and Mip Sampling

**Date:** 2026-11-21
**Status:** IMPLEMENTED AND GPU-VERIFIED for the **narrow native cube resource/sampling milestone**
**Backends:** D3D12 and Vulkan on THINKCOCO (RTX 4060 Laptop GPU)
**Prerequisite:** [H0.2A HDR render/sample](BLACK_HORIZON_H0_2A.md) and [H0.1C.2 versioned resource binding](BLACK_HORIZON_H0_1C_2.md)
**Next:** H0.2C environmental resource data ingress + HDR scene/render-graph integration, followed by actual sky/IBL shading

## Purpose

Give Black-Horizon **real six-direction HDR environment image resources**, not
a stitched skybox imitation. Create a native six-face RGBA16_Float cubemap
with explicitly declared mip count; render each face/mip into a real
subresource; sample by 3D direction and exact mip LOD in a shader.

This milestone is the resource foundation for future environmental
radiance/reflections. It **does not yet implement physically based sky
scattering, GGX-prefiltered reflections, diffuse convolution, scene-integrated
PBR IBL, an HDRI asset pipeline, or an artist-controlled sky actor.**

## Backend-neutral contract

- `TextureDesc.dimension` adds `TextureDimensionV1`:
  `Texture2D` default and `Cube` opt-in.
- `TextureDesc.mipLevels` defaults to **1** for existing 2D images.
  The new cube capability requires square **RGBA16_Float**,
  render-target+sampled usage, 1..8 mips and a valid spatial
  mip count for the requested face width.
- Six cube faces: **+X, -X, +Y, -Y, +Z, -Z**, in that order.
- `IDevice::BeginTextureCubeFacePass(command,cube,depth,face,mip,clear)`
  renders into one selected face/mip. The depth target must match the
  selected mip extent and have depth-attachment state. The caller
  performs whole-resource image state transitions before/after face work.
- `GraphicsResourceKindV1::SampledTextureCube` is now supported by the
  **one-fragment-resource** versioned layout. The new typed call
  `BindGraphicsCubeV1(command,logicalBinding,texture)` requires a matching
  Cube pipeline, a true Cube image, `TextureUsage::Sampled` and
  `TextureState::ShaderRead`.
- A Cube is never silently accepted by the existing Texture2D binder;
  unimplemented cube/mip requests on D3D11/D3D9/OpenGL/WebGL/WebGL1/
  WebGPU explicitly fail closed.
- Existing single-mip 2D textures and H0.1C.3 two-texture+UBO layouts
  remain backwards-compatible.

## D3D12 implementation

- Committed 2D texture resource with `DepthOrArraySize=6` and
  `MipLevels` from the new texture description.
- A **single texture-owned RTV heap with six times mipCount slots**
  defines each subresource using
  `D3D12_RTV_DIMENSION_TEXTURE2DARRAY`,
  `FirstArraySlice=face` and `MipSlice=mip`.
- Typed shader-resource view uses
  `D3D12_SRV_DIMENSION_TEXTURECUBE`, the correct native color
  format and the complete mip count.
- Full-resource transition uses
  `D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES`; per-face/mip view
  selection never changes the underlying shader resource handle.
- Cube textures are excluded from the 2D copy-to-buffer path and the
  legacy 2D render-target pass.
- Existing fence-backed retirement protects the cubemap image,
  its dedicated RTV heap and graphics descriptor snapshots.

## Vulkan implementation

- `VkImage` has `VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT`,
  `arrayLayers=6` and the declared `mipLevels`; `VkImageView`
  for sampling is `VK_IMAGE_VIEW_TYPE_CUBE`, six layers and the
  full mip range.
- **Six × mipCount** additional `VK_IMAGE_VIEW_TYPE_2D` views
  select one face and mip as a dynamic-rendering attachment.
- Each extra view is tracked and fence-retired independently,
  before the owning image/memory is ultimately released. A partial
  view-creation failure destroys all previously created native views.
- Whole-image texture barriers now cover **all faces and mip levels**;
  the cube-only sampler permits explicit LOD above zero.
- Vulkan format-feature validation from H0.2A remains active,
  requiring float color attachment, sampled image, and linear filter
  support where needed.

## Actual GPU pixel evidence

The test creates a **64 × 64 × 6 HDR cubemap with two mip levels**.
A rendering pass writes one exact float color into each face's mip 0,
then `(0.5,0.5,0.5)` into every face of mip 1.

After transition to shader-read, native `TextureCube` (HLSL `t3/s3`)
and `samplerCube` (Vulkan set 0 binding 3) fragment shaders
read the direction supplied in vertex COLOR. A deliberately simple
Reinhard curve makes the sampled HDR colors readable in an RGBA8
swapchain: `y=x/(1+x)`. All 7 readbacks match exactly on both GPUs.

| Direction/LOD | D3D12 GPU readback RGB | Vulkan GPU readback RGB |
| --- | --- | --- |
| +X, mip0 | **204,0,0** | **204,0,0** |
| -X, mip0 | **0,204,0** | **0,204,0** |
| +Y, mip0 | **0,0,204** | **0,0,204** |
| -Y, mip0 | **204,204,0** | **204,204,0** |
| +Z, mip0 | **204,0,204** | **204,0,204** |
| -Z, mip0 | **0,204,204** | **0,204,204** |
| +X, **mip1** | **85,85,85** | **85,85,85** |

The test also verifies:
- Nonsquare cubes and excessive mip counts fail at creation.
- Cube face 6, mip 2 (out of range), and wrong-size depth target fail.
- Cube binding at wrong logical slot fails; attempting to bind it as
  Texture2D fails; using a depth texture as Cube fails.
- Final sampled cube resource is destroyed **after GPU Submit but
  before the completion-fence wait**. Both GPUs still return the
  correct mip-1 pixels, covering image/view/descriptor lifetime.

New regression harness:
`tests/black_horizon_cube_rhi_test.h`.
Canonical shader sources: `engine/shaders/black_horizon_sampled_sources.h`,
`black_horizon_cube_lod0.frag`, `black_horizon_cube_lod1.frag` and
generated SPIR-V header files.

## Whole-engine regression and parallel fixture hardening

**Complete Debug and Release CMake builds both passed.** In each config,
**57/57 enabled CTest cases passed**, 58 registered,
one intentionally disabled `rhi_vulkan_igpu`, no enabled failures.

One initial parallel Debug run exposed an **unrelated existing
test-fixture collision**: D3D12 and Vulkan atlas tests wrote the same
`black_mesh_renderer_preprocessed.bsx` temp file. The Vulkan
test passed in isolation. The test fixture now appends the Windows
process ID to the temp filename. Re-running the full Debug and Release
suites resulted in **57/57 passing each**. No Black-Mesh renderer or
geometry algorithm was altered.

Ignored local verification logs:
`build/h0-2b-focused-Debug-build.log`,
`build/h0-2b-focused-Release-build.log`,
`build/h0-2b-full-Debug-build.log`,
`build/h0-2b-full-Debug-ctest.log`,
`build/h0-2b-full-Release-build.log`,
`build/h0-2b-full-Release-ctest.log`.

## Deliberate limitations and next task

- This is a **render-filled cube**, not a complete texture-asset upload
  system; it currently requires renderable RGB16 floating-point faces.
  True HDRI loading, staging/synchronization into subresources and
  reusable HDR cubemap asset representations are **H0.2C**.
- The test uses a small 2-level mip chain with explicit authored colors;
  it does **not** generate a physically meaningful GGX specular
  prefilter or diffuse irradiance convolution.
- Fragment pipeline support is for **one Cube resource at one declared
  binding**. A joint material Cube+2D+UBO resource layout and
  persistent material/environment bind groups need separate gates.
- No atmosphere LUTs, sun actor, scene HDR render-graph integration,
  exposure system, skybox presentation, postprocess, shadow map,
  reflection probes or PBR environment response are implied.
- Texture-array and 2D multi-mip creation/aliasing remain gated.
  Cube placed/aliased textures deliberately fail closed.
- H0.2C should bridge these real GPU cube assets to a high-dynamic-range
  scene/frame-graph path and materials, while preserving typed native
  resource validation and Black-Mesh v1 modularity.

## Primary API references

- Khronos Vulkan cube image and view constraints:
  https://docs.vulkan.org/spec/latest/chapters/resources.html
- Khronos `VkImageViewCreateInfo`:
  https://docs.vulkan.org/refpages/latest/refpages/source/VkImageViewCreateInfo.html
- Microsoft `D3D12_SHADER_RESOURCE_VIEW_DESC`:
  https://learn.microsoft.com/en-us/windows/desktop/api/d3d12/ns-d3d12-d3d12_shader_resource_view_desc
- Microsoft `D3D12_TEX2D_ARRAY_RTV`:
  https://learn.microsoft.com/en-us/windows/win32/api/d3d12/ns-d3d12-d3d12_tex2d_array_rtv

**Git:** Local uncommitted work on top of previously pushed commit
`5703dda`. No commit, push, reset or clean was performed here.
