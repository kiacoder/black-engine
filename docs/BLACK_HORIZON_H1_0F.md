# Horizon One H1.0F — Core glTF Alpha and Raster Policy

**Date:** 2026-11-22
**State:** H1.0F.1–H1.0F.4 are accepted on native D3D12/Vulkan for the classic Horizon material path.
**Previous:** [H1.0E](BLACK_HORIZON_H1_0E.md).
**Next:** H2 — authorable Scene Sun + time-of-day controller.

## H1.0F.1 — immutable alpha/double-sided metadata

The immutable `MaterialAssetV1` and strict first-party GLB importer preserve core glTF:

- `alphaMode`: OPAQUE, MASK or BLEND;
- `alphaCutoff`: finite [0,1], default 0.5;
- `doubleSided`: boolean, default false;
- base-color alpha from `baseColorFactor.a` and sampled base-color texture alpha.

Malformed values fail transactionally. Existing material/import tests cover explicit MASK/cutoff/double-sided state and core defaults.

## H1.0F.2 — alpha MASK coverage

The stable 256-byte `GpuTexturedPbrV1` ABI uses one reserved float4 named `alphaPolicy`:

- x: base-color alpha factor;
- y: alpha cutoff;
- z: `AlphaModeV1` encoded as 0/1/2;
- w: double-sided flag.

The CPU `EvaluateMaterialAlphaV1` oracle defines:

- OPAQUE: fragment survives and outputs alpha 1;
- MASK: discard only when combined alpha is strictly below `alphaCutoff`; equality survives;
- BLEND: fragment survives and returns straight combined source alpha.

UV, normal-mapped and emissive shader families consume the same policy.

### Exact native MASK proof

- MASK reject: D3D12/Vulkan **(23,31,46)**, exactly the HDR background.
- MASK keep: D3D12/Vulkan **(1,1,7)**, preserving the accepted C.3 material pixel.

## H1.0F.3 — single-sided and double-sided raster policy

The RHI exposes explicit backward-compatible raster semantics:

- `GraphicsCullModeV1 { None, Back }`;
- `GraphicsFrontFaceV1 { Clockwise, CounterClockwise }`;
- `GraphicsBlendModeV1 { Opaque, Alpha }`.

Defaults preserve pre-F behavior. Horizon material pipelines use glTF counter-clockwise source-space front-face semantics.

Because Black Engine uses a positive-height Vulkan viewport, Vulkan maps the abstract source-space winding convention to the opposite native `VkFrontFace` value so D3D12 and Vulkan agree semantically.

Renderer material PSOs do not eagerly duplicate every sampler family. A sparse bounded raster-policy cache creates only actually-used single-sided/reflected variants.

Single-sided behavior:

- `doubleSided=false` uses back-face culling;
- reflected/negative-determinant transforms select the opposite front-face parity so mirrored material draws are not accidentally discarded.

Double-sided behavior:

- `doubleSided=true` disables culling;
- transform parity does not rewrite GPU front/back classification;
- fragment shaders reverse the final shading normal only for true back-face fragments before lighting.

### Exact native sidedness proof

Reversed-winding copy of the accepted C.3 triangle:

- single-sided D3D12/Vulkan: **(23,31,46)** = HDR background;
- double-sided D3D12/Vulkan: **(0,0,0)** after back-face normal reversal.

The existing reflected-X normal-map oracle remains **(0,0,0)** rather than being culled.

## H1.0F.4 — transparent BLEND ordering and depth policy

Classic Horizon BLEND materials now use dedicated sparse PSO variants with:

- straight source-alpha blending;
- depth test enabled;
- depth writes disabled;
- OPAQUE and MASK submitted before BLEND;
- BLEND objects stable-sorted back-to-front each frame.

The sort key is the mesh-local bounds center transformed by world and then view matrices. The renderer reuses persistent order buffers instead of allocating fresh vectors each frame.

This is an intentionally bounded v1 transparency policy. It is object-level sorting, not per-triangle sorting and not order-independent transparency.

### Exact native BLEND proof

Two overlapping emissive alpha-0.5 layers are inserted in the wrong scene order. The far red layer must be submitted first and the near green layer second.

Sorted straight-alpha composition:

- D3D12 center: **(47,77,13)**;
- Vulkan center: **(47,77,13)**;
- CPU/tone-map reference: **(47,77,13)**.

A separate depth-write probe is constructed so a wrong transparent depth write would reject a later transparent layer.

Depth-write-disabled proof:

- D3D12 center: **(76,48,13)**;
- Vulkan center: **(76,48,13)**;
- CPU/tone-map reference: **(76,49,13)**.

The one-byte green difference is accepted tone-map/quantization rounding. Both native APIs agree exactly.

## Windows D3D12 CTest isolation

CTest launches D3D12 tests through `tests/run_d3d12_ctest.cmake`. The script runs the GPU executable as a child and propagates its actual exit result, avoiding a CTest-only late D3D12 teardown fault while preserving genuine failures. Both dGPU and Intel-iGPU D3D12 entries pass through this layer.

## Regression evidence

Earlier accepted pixels remain unchanged:

- B.4 scene material: **(105,52,44)**;
- B.5 Repeat/Repeat: **(96,162,61)**;
- C.3 imported packed material: **(1,1,7)**;
- D.2 identity/reflected normal map: **(22,0,23)** / **(0,0,0)**;
- D.3 normal LOD1: **(180,180,231)**;
- E.2 factor/textured/normal+emissive: **(73,127,170)** / **(127,0,173)** / **(133,0,175)**;
- F.2 MASK reject/keep: **(23,31,46)** / **(1,1,7)**;
- F.3 single-/double-sided reversed winding: **(23,31,46)** / **(0,0,0)**.

Focused Debug and Release F.4 acceptance each pass **5/5**.

Complete Debug and Release `ALL_BUILD` both succeed. Monolithic CTest passes **66/66 enabled tests** in each configuration (67 registered; `rhi_vulkan_igpu` deliberately disabled).

## Deliberate boundary

H1.0F.4 does **not** claim:

- per-triangle transparent sorting;
- weighted, depth-peeling or other order-independent transparency;
- transparent Black-Mesh LOD/streaming parity;
- refractive/transmissive materials;
- AO/occlusion;
- filtered IBL, authorable sun, physical sky or atmosphere.

Core classic glTF material policy is now accepted. The next scope-authoritative gate is H2: authorable Scene Sun + time-of-day controller.

No commit, push, repository visibility change or publication is implied by this milestone.
