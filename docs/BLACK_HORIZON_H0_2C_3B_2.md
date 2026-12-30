# Horizon One H0.2C.3B.2 — HDR environment/material graphics bindings

**Build note.** Generated header paths below describe the original build. See the [shader synchronization policy](SHADER_SYNC_POLICY.md) for current inputs and generated outputs.

**Date:** 2026-11-21
**Status:** IMPLEMENTED and verified using native D3D12/Vulkan GPU pixel tests.
**Previous:** [H0.2C.3B.1 scene HDR graph](BLACK_HORIZON_H0_2C_3B_1.md).
**Next:** H1: a real glTF-oriented textured metallic-roughness BRDF with
environment diffuse irradiance and prefiltered specular IBL built on
the now-proven joint graphics bindings. These lighting techniques are
NOT included in this descriptor milestone.

## New contract

`IsGraphicsEnvironmentMaterialLayoutV1(layout)` validates exactly
three distinct, fragment-stage logical resource bindings in any order:

1. one `GraphicsResourceKindV1::SampledTexture2D` (currently RGBA8 albedo),
2. one `GraphicsResourceKindV1::SampledTextureCube` (RGBA16F environment),
3. one `GraphicsResourceKindV1::UniformBuffer` (256-byte HostVisible).

Bindings may be arbitrarily numbered in [0,15], but cannot collide
with each other. The sample shader uses `t3/s3` for the 2D texture,
`b5` for the uniform, and `t7/s7` for the Cube (Vulkan set=0,
bindings 3/5/7). The previous supported layouts remain unchanged:
a single sampled 2D, a single sampled Cube, and two sampled 2Ds +
one uniform buffer. Invalid shapes/kinds/stages fail explicitly.

## D3D12 changes

- Root signatures accept the mixed typed layout with three descriptor
  tables plus two static samplers for the respective logical texture
  bindings. Cube slots create `D3D12_SRV_DIMENSION_TEXTURECUBE`
  descriptors with the actual Cube mip count; 2D slots use
  `D3D12_SRV_DIMENSION_TEXTURE2D`.
- `BindGraphicsCubeV1` now recognizes mixed pipelines while still
  requiring a real `Sampled|ShaderRead` Cube. Binding a 2D resource
  to the Cube slot or the wrong logical binding fails.
- `CommitGraphicsMultiResourceSnapshot` verifies the resource
  dimension against each declared binding and records a single
  immutable three-descriptor snapshot per draw in a shader-visible
  heap page. The shared fence-retired descriptor allocator and
  previous graphics paths are reused; old draws are not rewritten.

## Vulkan changes

- The new layout creates a three-binding descriptor-set layout:
  two combined image samplers (one 2D, one Cube) and one uniform
  buffer, all visible to the fragment stage.
- A mixed Cube uses the existing `BindGraphicsCubeV1` API; type,
  usage and `ShaderRead` state are verified on bind and again before
  each draw. The texture-slot ordering follows declaration order,
  not HLSL/Vulkan binding-number order.
- The shared sampler supports Cube mip LOD for mixed layouts.
  Each draw obtains an immutable descriptor set, with separate
  Vulkan descriptor-pool pages recycled only after the frame-slot
  completion fence.
- The shader source is in
  `engine/shaders/black_horizon_sampled_sources.h`.
  GLSL was compiled to SPIR-V in
  `engine/shaders/generated/black_horizon_environment_material_frag.h`,
  and added to the Vulkan's exact-source shader mapping.

## GPU regression proof

New shared RHI test:
`tests/black_horizon_environment_material_rhi_test.h`,
called by both `rhi_d3d12` and `rhi_vulkan`.

The fixture renders a real RGBA8 material image (0.25,0.5,1),
six distinct HDR cubemap faces, with +X carrying
(4.0,1.0,0.25) *linear radiance*, and two different 256-byte
fragment uniform buffers. A reference triangle samples the +X
Cube direction. The diagnostic fragment shader computes
`radiance = albedo * weights.x + environment * weights.y`,
followed by simple Reinhard mapping `radiance / (1 + radiance)`.

| Draw | Weight on albedo | Weight on Cube | D3D12 RGB8 | Vulkan RGB8 |
| --- | --- | --- | --- | --- |
| Left | 0.25 | 0.50 | (172,98,70) | (172,98,70) |
| Right | 0.75 | 0.25 | (138,98,114) | (138,98,114) |

Both backends were also verified with the layout declarations
**shuffled** so the Cube appears before the 2D image. Values
remained byte-identical for both draws on both APIs.

The right draw executes **352 additional uniform-buffer binding
and indexed-draw snapshots**, enough to cross the 1024-descriptor
D3D12 heap-page boundary and several 32-set Vulkan pool pages.
The left draw must retain its earlier descriptor snapshot.
The test also rejects a 2D image in the Cube slot, a Cube in
the 2D slot, logical slot mismatches and drawing before the
Cube has been bound. Cube and one light UBO handles are retired
immediately after submit, before the owning GPU fence wait,
exercising fence-safe in-flight retirement.

## Validation and scope boundaries

Native D3D12/Vulkan RHI tests pass with ordered/shuffled
layouts and 352-draw descriptor page growth in both configurations.
The **full Black Engine Debug build succeeded and all 61/61 enabled
CTests passed**. The **full Release build succeeded and all 61/61
enabled CTests passed**. There are 62 total registered tests, with
one pre-existing Vulkan iGPU test disabled. Existing Black-Mesh and
renderer regressions remain green. The ignored verification logs are:
`build/h0-2c3b2-full-Debug-build.log`,
`build/h0-2c3b2-full-Debug-ctest.log`,
`build/h0-2c3b2-full-Release-build.log`, and
`build/h0-2c3b2-full-Release-ctest.log`.

**Not implemented:** This fixture is an intentionally analytic
environment/material *resource-layout* proof. It does not
implement a physically correct BRDF or GLTF material graph:
no GGX roughness prefilter, split-sum lookup, diffuse irradiance,
material normal mapping, Fresnel-conserving specular, or sky actor
is claimed. Real HDR panorama file decoding and uploading are
independently proven in H0.2C.3A; this test's Cube faces are
programmatically generated, not imported sky photographs.
H0.2C.3B.1's HDR scene rendering remains opt-in.

The existing Black-Mesh render paths are not replaced, and
Black-Mesh-specific lighting parity remains a separate gate.
No commit/push/reset/clean operation was performed; local
changes remain on `main` above checkpoint `5703dda`.
