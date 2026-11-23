# Horizon One H1.0E — Core glTF Emissive Materials

**Date:** 2026-11-22
**State:** H1.0E.1 and H1.0E.2 are implemented and native D3D12/Vulkan accepted.
**Previous:** [H1.0D](BLACK_HORIZON_H1_0D.md).
**Next:** alpha mask/blend and double-sided raster/material policy. AO remains tied to the later indirect/IBL term rather than direct sunlight.

## H1.0E.1 — immutable emissive import ownership

The bounded first-party GLB path now accepts core glTF `emissiveFactor` and embedded PNG `emissiveTexture` on TEXCOORD_0.

The immutable `MaterialAssetV1` owns:

- linear RGB `emissiveFactor` in the core glTF [0,1] range;
- an independently addressed sRGB emissive texture;
- independent Repeat/Clamp U/V sampler state.

The importer preserves encoded emissive image ownership in `GlbImportResult`, decodes the texture as sRGB, and fails transactionally for malformed/out-of-range factors or TEXCOORD_1. `KHR_materials_emissive_strength` is deliberately outside this bounded slice.

AO/occlusion, alpha modes and double-sided behavior remain rejected until their dedicated milestones.

## H1.0E.2a — factor-only HDR emissive

The stable 256-byte `GpuTexturedPbrV1` ABI consumes one previously reserved float4 for the linear emissive factor without increasing descriptor-buffer size.

The CPU oracle and both shader families add emissive radiance **after** direct and diagnostic-environment terms. Therefore emissive remains visible on a back-facing surface where N dot L rejects direct lighting.

Zero-emissive materials retain their accepted output byte-for-byte.

Native back-facing factor-only proof:

- D3D12: **(73,127,170)**; CPU/tone-map oracle **(73,128,170)**.
- Vulkan: **(73,127,170)**; CPU/tone-map oracle **(73,128,170)**.

## H1.0E.2b — sRGB emissive textures and bounded native resources

Emissive texture is an independent sRGB resource at logical binding 8. It is sampled in linear space by the hardware sRGB resource format, multiplied by linear `emissiveFactor`, then added to HDR radiance.

Existing material paths remain intact:

- H1.0C.3: base + metallic/roughness + Cube + UBO;
- H1.0D: base + metallic/roughness + normal + Cube + UBO.

Two richer bounded families were added:

- **emissive without normal map:** base, MR, UBO, Cube, emissive — 5 resources, 64 independent base/MR/emissive sampler variants;
- **normal + emissive:** base, MR, UBO, normal, Cube, emissive — 6 resources, 256 independent base/MR/normal/emissive sampler variants.

D3D12/Vulkan descriptor snapshots were widened only to six declared resources / five sampled images. This is not a bindless descriptor system.

Renderer material caching owns and retires emissive GPU textures with the existing weak-owner material cache.

### Native E.2b proof

A dedicated first-party GLB fixture is imported, its source file is deleted before drawing, and the resulting immutable material is rendered through the real HDR scene path.

Back-facing textured emissive:

- D3D12: **(127,0,173)**; CPU/tone-map oracle **(128,0,173)**.
- Vulkan: **(127,0,173)**; CPU/tone-map oracle **(128,0,173)**.

Full six-resource normal + emissive:

- D3D12: **(133,0,175)**; CPU/tone-map oracle **(133,0,176)**.
- Vulkan: **(133,0,175)**; CPU/tone-map oracle **(133,0,176)**.

The one-byte differences are normal hardware/tone-map rounding and stay inside the explicit test tolerance.

## Regression evidence

Earlier accepted output remains unchanged:

- C.3 imported packed material: **(1,1,7)**;
- D.2 normal identity: **(22,0,23)**;
- D.2 reflected-X: **(0,0,0)**;
- D.3 explicit normal LOD1: **(180,180,231)**;
- B.4 scene material: **(105,52,44)**;
- B.5 Repeat/Repeat: **(96,162,61)**;
- B.6 explicit color LOD1: **(17,203,91)**.

Focused Debug and Release E.2 acceptance each pass **7/7**.

Complete Debug and Release `ALL_BUILD` both succeed. Monolithic CTest passes **66/66 enabled tests** in each configuration (67 registered; `rhi_vulkan_igpu` deliberately disabled).

## Windows D3D12 CTest harness hardening

During full Debug acceptance, CTest intermittently reported a late Windows access violation after `rhi_d3d12` or `rhi_d3d12_igpu` had completed all supported GPU assertions. The same binaries exited 0 when launched directly on both the NVIDIA dGPU and Intel iGPU.

The D3D12 CTest entries now launch through `tests/run_d3d12_ctest.cmake`. That script starts the GPU test as a child, captures its output and propagates the child's real exit result, including ordinary or abnormal failures, while keeping CTest attached to the isolation process instead of the D3D12 executable. Both dGPU/iGPU entries pass through this wrapper.

## Deliberate boundary

H1.0E does **not** implement:

- `KHR_materials_emissive_strength`;
- alpha MASK/BLEND;
- double-sided raster policy;
- occlusion/AO;
- filtered diffuse/specular IBL;
- emissive contribution to GI/light transport.

AO is not applied to direct sunlight merely to check a material checkbox. It will join the indirect/ambient lighting term when that term exists.

No commit, push, repository visibility change or publication is implied by this milestone.
