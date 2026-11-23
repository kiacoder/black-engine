# Horizon One H0.2C — Environment Asset Ingress

**Date:** 2026-11-21
**Status:** **H0.2C.1/.2, H0.2C.3A and H0.2C.3B.1 implemented + GPU verified. H0.2C.3B.2 joint Cube/material/light bindings open.** See [file decoder](BLACK_HORIZON_H0_2C_3A.md) and [native scene HDR graph](BLACK_HORIZON_H0_2C_3B_1.md).
**Previous:** [H0.2B native cubemap faces and mips](BLACK_HORIZON_H0_2B.md)
**Goal:** bring actual file-decoded linear HDR radiance into GPU cubemaps; integrate production HDR scene/render-graph and environment lighting next.

## Executive snapshot

H0.2B proved a Cube can be **filled by GPU render passes**. H0.2C.1
proves CPU-provided **binary RGBA16_Float texels** can be copied into all
six faces and two mips using an explicit staging-buffer contract. H0.2C.2
adds a reusable, renderer-independent conversion from **decoded linear
RGB32F equirectangular panorama pixels** to a packed, correctly aligned
RGBA16_Float cubemap staging asset, then proves that output reaches
the GPU and is sampled correctly on D3D12 and Vulkan.

H0.2C.3A now adds a bounded file-backed Radiance RGBE decoder to the
CPU preparation and GPU upload path. A broader image-format importer,
skybox actor, integrated HDR scene frame graph and physically based
IBL renderer are still **not** implemented.

## H0.2C.1: Native GPU face/mip upload

New RHI entry point:

`IDevice::CopyBufferToCubeFaceMipV1(command,uploadBuffer,bufferOffset,rowPitchBytes,cube,face,mip)`

- The source is **HostVisible**, `BufferUsage::CopySource`, with CPU
  contents already populated. The destination is an actual
  `RGBA16_Float` cubemap with `TextureUsage::CopyDestination` in
  `TextureState::CopyDestination`.
- Buffer offset is aligned to **512 bytes**; row pitch is aligned to
  **256 bytes**, and at least `mipWidth*8` bytes.
- Copy region: one cube face, one mip, one whole two-dimensional
  subresource. Face and mip bounds are validated before commands
  are recorded. Incompatible usage, state, buffer size and pitch are
  rejected. Bytes are **RGBA16 little-endian half-float** texels.
- The transfer is **asynchronous with the GPU**; the HostVisible source
  must not be mutated or recycled until submission fence completion.
- D3D12: `CopyTextureRegion` from an upload heap
  `D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT` into a destination cube
  subresource with index `mip + face*mipCount`. It deliberately does
  **not** transition the upload heap out of `GENERIC_READ`.
- Vulkan: `vkCmdCopyBufferToImage`, using face layer and mip selection,
  row-length in **texels**, not bytes, against
  `VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL`. Source CPU memory is
  HOST_VISIBLE/HOST_COHERENT and written before queue submission;
  subsequent cube transition to `ShaderRead` is a real GPU barrier.
- Older D3D11/D3D9/OpenGL/WebGL/WebGL1/WebGPU backends retain
  unsupported default behavior, not simulated support.
- All low-level regression tests keep old GPU-render-filled cubemap
  fixtures independent from new CPU-upload fixtures.

### GPU evidence

One 64×64 six-face RGBA16_Float cube has two mip levels.
CPU code packs 12 subresources with deliberately padded rows
(768 bytes/mip0, 512 bytes/mip1). Each region is then uploaded using
the native API, with no GPU cube-face render pass.

| Face / mip | D3D12 GPU pixel | Vulkan GPU pixel |
| --- | --- | --- |
| +X, mip0 | (204,0,0) | (204,0,0) |
| -X, mip0 | (0,204,0) | (0,204,0) |
| +Y, mip0 | (0,0,204) | (0,0,204) |
| -Y, mip0 | (204,204,0) | (204,204,0) |
| +Z, mip0 | (204,0,204) | (204,0,204) |
| -Z, mip0 | (0,204,204) | (0,204,204) |
| +X, mip1 | (85,85,85) | (85,85,85) |

These values are downstream of sample-by-direction plus a simple
Reinhard display map `x/(1+x)`. The staging BufferHandle is retired
**after submit and before fence wait**, exercising in-flight lifetime.
Bad source usage, offset, row pitch, face, mip or source length is
rejected.

## H0.2C.2: Backend-neutral environment preparation

New engine module:
- `engine/black_horizon_environment_asset.h`
- `engine/black_horizon_environment_asset.cpp`
- `tests/black_horizon_environment_asset_tests.cpp`

Function:

`PrepareHdrCubeFromEquirectangular(rgb32f,width,height,cubeFaceSize,mipCount,out,error)`

- Input: **decoded** top-left-origin linear RGB32F equirectangular
  panorama pixels, with exactly `width*height*3` floats. Values must
  be finite, nonnegative and within binary16 representable range
  `0..65504`. Invalid data and dangerous allocations fail before
  any GPU interaction.
- Output: `PreparedHdrCube` with one aligned `HdrCubeUploadSlice`
  for each face/mip, plus the contiguous padded `std::vector<uint8_t>`
  of RGBA16F texels. No graphics API code or file reader is in this
  module. Face order matches the native RHI.
- Direction mapping: x-positive longitude corresponds to panoramic
  `u=0.5`; +Z corresponds to `u=0.75`, -Z to `u=0.25`,
  +Y to the top. Horizontal bilinear samples wrap across the pano
  seam; vertical sampling clamps. Pixel center sampling used.
- Output uses binary16 round-to-nearest-even conversion. A=1.0.
  CPU verification checks `4.0/1.0/0.25/1.0` become exact
  `0x4400,0x3c00,0x3400,0x3c00`, and that face/mip offsets and
  row padding obey the RHI upload contract.
- CPU tests reject zero/oversized dimensions, invalid mip count,
  truncated input, NaN/infinity, negatives and values above binary16
  range. Longitude and latitude gradients verify that the transform
  does not simply broadcast the input image.

### End-to-end GPU proof from panorama data

A decoded RGB32F constant panoramic fixture carrying linear
`(4.0,1.0,0.25)` was converted to a 64-face-resolution cubemap
with two mip levels, uploaded with the new native copy method, sampled
via the existing `TextureCube` shader, and read back.

**Both D3D12 and Vulkan:** `(204,127,51)` on **all six directions**
and on **mip 1**. This verifies the data preparation -> upload ->
shader sampling chain. The CPU directional gradient oracle validates
panoramic orientation separately.

## Build and regression evidence

- Dedicated new CPU test: `black_horizon_environment_asset`.
- Native `rhi_d3d12` and `rhi_vulkan` suites include both
  raw half-float staging and prepared equirectangular end-to-end tests.
- CMake links the module into existing `black_horizon` static
  library, preserving the current renderer dependency graph.
- At the H0.2C.2 checkpoint CTest had **59 registered tests**,
  **58 enabled**, and one pre-existing disabled
  `rhi_vulkan_igpu`. Verify actual current build results from
  `build/h0-2c-full-Debug-ctest.log` and
  `build/h0-2c-full-Release-ctest.log`; they are ignored build
  products rather than tracked source files.
- The previously corrected independent process-specific Black-Mesh
  BSX fixture names remain in place to avoid CTest concurrency races.

## Completed file decoding and remaining H0.2C.3B+ work

1. **H0.2C.3A completed:** bounded Radiance RGBE `.hdr` file
   decoder handles standard modern scanline RLE, flat RGBE,
   eight orientations and cumulative EXPOSURE metadata. The H0.2C.2
   preparation module now receives decoded linear RGB32F directly
   from real disk files. Unsupported XYZE and old sentinel-run
   compression deliberately fail closed. The latest regression
   baseline is 60 registered / 59 enabled, all enabled passing.
   See [H0.2C.3A GPU proof](BLACK_HORIZON_H0_2C_3A.md).
2. **Scene/frame-graph HDR:** a backend-neutral high-dynamic-range
   scene color target, explicit scene/color/post-process passes,
   exposure/tone-map and compositing into the swapchain. The existing
   GPU test shader is diagnostic, not the production frame graph.
3. **Environment bindings:** a PBR shading resource layout with the
   environment cube, material textures and lighting uniform buffers
   bound simultaneously; current cube support is one Cube per
   fragment pipeline, separate from the H0.1C.3 2D+UBO layout.
4. **Physically based IBL:** diffuse irradiance convolution,
   roughness-dependent GGX environment prefilter, BRDF lookup and
   correct metal/dielectric response. Current mip levels are
   resolution samples, **not** GGX roughness levels.
5. **Atmosphere, Sun/Sky sync, shadows, fog and Black-Mesh parity**
   remain later Horizon One roadmap gates.

## Source references

- Microsoft `CopyTextureRegion` and placed-footprint upload:
  https://learn.microsoft.com/en-us/windows/win32/direct3d12/upload-and-readback-of-texture-data
- Khronos `vkCmdCopyBufferToImage`:
  https://docs.vulkan.org/refpages/latest/refpages/source/vkCmdCopyBufferToImage.html
- Khronos buffer-image copy regions:
  https://docs.vulkan.org/spec/latest/chapters/copies.html
- Radiance RGBE format reference (used by completed H0.2C.3A decoder):
  https://radsite.lbl.gov/radiance/refer/filefmts.pdf

**Git:** work is local, uncommitted, and layered onto the last pushed
private `main` commit `5703dda`. No reset/clean/commit/push was
performed during this milestone.
