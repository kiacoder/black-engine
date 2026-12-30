# Horizon One H0.1C.2 — Versioned Cross-Backend Graphics Resource Layout

**Build note.** Generated header paths below describe the original build. See the [shader synchronization policy](SHADER_SYNC_POLICY.md) for current inputs and generated outputs.

**Historical milestone.** The [November 21 checkpoint](REPOSITORY_CHECKPOINT_2026-11-21.md) was followed by [H0.1C.3](BLACK_HORIZON_H0_1C_3.md). See [current status](CURRENT_STATUS.md) for later work.

**Date:** 2026-11-21
**Status:** Completed and verified for first consumer (one sampled fragment Texture2D).
**Primary engines:** Native D3D12 and Vulkan on THINKCOCO.
**Scope:** Deliberately incremental; NOT the full material/light descriptor system.

## Problem solved

Previously, `PipelineDesc::sampledColorTextureV1` requested a hard-coded
graphics texture at slot zero. H0.1C.2 introduces one explicit, versioned
graphics resource layout descriptor; the same binding number is translated
to the native D3D12 and Vulkan shader interfaces.

## Public RHI contract

- `GraphicsResourceKindV1`: SampledTexture2D, SampledTextureCube,
  UniformBuffer, ReadOnlyStorageBuffer, ComparisonTexture2D. All kinds are
  in the schema, but only the first is implemented by H0.1C.2.
- `GraphicsResourceStageV1`: Vertex and Fragment.
- `GraphicsResourceBindingV1`: logical binding number, kind, visibility.
  Binding numbers currently 0-15; duplicates are invalid.
- `GraphicsResourceLayoutV1`: version (must equal 1), borrowed pointer to
  bindings, binding count (1-16). `ValidateGraphicsResourceLayoutV1`
  rejects invalid version, null pointer, empty/oversize layouts, unknown
  kinds/visibility, out-of-range binding numbers and duplicates.
- `PipelineDesc::graphicsResourceLayoutV1`: optional, mutually exclusive
  with legacy `sampledColorTextureV1`. The native pipeline copies the
  required binding numbers at creation; it never retains the caller pointer.
- `IDevice::BindGraphicsTexture2DV1(command, binding, texture)`: binds an
  explicit logical fragment sampled RGBA8 Texture2D. Refuses incompatible
  pipeline binding or unsupported texture state/usage.
- Existing `BindSampledColorTextureV1` remains compatible and maps
  to logical binding zero on native backends.
- Unsupported backends (D3D11, D3D9, OpenGL, WebGL, WebGL1, WebGPU) fail
  closed on any versioned graphics resource layout instead of accepting
  a pipeline with silently missing resource descriptors.

## Native implementation

**D3D12:** the sampled SRV root descriptor-table range uses `tN` and
the static linear-clamp sampler uses `sN` from the V1 layout's declared
binding `N`. The existing per-command-allocator-slot 1,024-entry SRV
page allocator supplies immutable descriptors; the native pipeline owns
the root table index and binding value.

**Vulkan:** the sampled combined-image sampler descriptor uses
`set=0, binding=N`. Each graphics draw uses a fence-safe descriptor
snapshot from the existing per-pipeline Vulkan descriptor pools. The
native pipeline owns its copy of the binding number and layout/sampler.

**First implemented subset:** a layout with exactly one binding, whose
kind is SampledTexture2D and visibility is Fragment. Other resources
are deliberately rejected at pipeline creation. This keeps the current
feature honest while allowing a stable schema to expand in later slices.

## Verified GPU tests and negative tests

- Added two canonical shader versions for logical **binding 3**:
  `kSampledLayoutPixelHlsl` (HLSL `t3/s3`) and
  `kSampledLayoutPixelGlsl` (Vulkan set=0 binding=3).
  New compiled GLSL file and generated SPIR-V include are
  `engine/shaders/black_horizon_sampled_layout.frag` and
  `engine/shaders/generated/black_horizon_sampled_layout_frag.h`.
- **Actual D3D12 readback:** binding 3 pixel = **(20,217,33)**.
- **Actual Vulkan readback:** binding 3 pixel = **(20,217,33)**.
- Both paths reject binding 0 for a pipeline declaring binding 3,
  including through the older zero-binding API.
- Invalid ABI version and duplicate binding declarations rejected.
- Versioned layout mixed with the old sampled flag rejected.
- UniformBuffer layout currently rejected by both native backends rather
  than pretending it was implemented.
- Test mutates the calling stack `GraphicsResourceBindingV1` after
  pipeline creation. Both backends still draw using the originally
  declared binding 3, demonstrating correct native layout ownership.
- Full **Debug** and **Release** builds completed successfully; complete
  CTest suite **57/57 enabled tests passed per configuration**.
  The pre-existing Vulkan iGPU test (1 of 58) remains disabled.
- `git diff --check` passed. Existing Black-Mesh changes preserved.
  No commits, pushes, resets, cleans, or unrelated rewrites.

## Not yet implemented

This milestone does NOT implement simultaneous multi-texture binding,
buffer-backed view/light/material descriptors, material bind groups,
cubemap sampling, HDR textures, general samplers, compare samplers,
mip chains, or a production descriptor layout generator. The schema
is versioned, but the binding implementation is deliberately narrowed
to the tested single-resource case.

## Next task — H0.1C.3

Implement a **multi-resource snapshot** (at least two sampled Texture2Ds
and one descriptor-backed per-frame constant/scene-light buffer) through
the versioned layout on D3D12 and Vulkan. Require all declared resources
to be bound before drawing; reject mismatches or missing entries and
maintain per-draw snapshot immutability across descriptor-page growth.
Verify actual two-texture blending and CPU-owned lighting parameters
through GPU pixel readback, then repeat Debug/Release and full
Black-Mesh regressions.

After the descriptor-backed constants work, **H0.2** should introduce
HDR targets and sampled cubemaps for real sky, reflections, and IBL.

## References

- D3D12 root signatures:
  https://learn.microsoft.com/en-us/windows/win32/direct3d12/creating-a-root-signature
- D3D12 descriptor tables:
  https://learn.microsoft.com/en-us/windows/win32/direct3d12/descriptor-tables-overview
- Vulkan descriptor set layout bindings:
  https://docs.vulkan.org/refpages/latest/refpages/source/VkDescriptorSetLayoutBinding.html
- Vulkan descriptor sets:
  https://docs.vulkan.org/spec/latest/chapters/descriptorsets.html
