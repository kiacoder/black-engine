# Horizon One H1.0D — tangent-space normal maps and TBN shading

**Date:** 2026-11-22
**State:** H1.0D.1–H1.0D.3 are implemented and native D3D12/Vulkan accepted.
**Previous:** [H1.0C](BLACK_HORIZON_H1_0C.md).
**Next:** AO, emissive, alpha and double-sided material completeness, followed by filtered IBL/sky/sun.

## H1.0D.1 — authored tangent + normal-texture ingress

The bounded GLB importer now accepts authored FLOAT VEC4 `TANGENT` data alongside POSITION/NORMAL/TEXCOORD_0. Tangent xyz must be normalized and handedness w must be exactly +1 or -1. `normalTexture` is decoded through the existing embedded PNG path as **linear** RGBA8, with independent Repeat/Clamp U/V metadata and signed finite glTF `scale` preserved in `MaterialAssetV1`.

The current bounded normal-map path deliberately requires authored NORMAL + TANGENT + TEXCOORD_0. Missing tangents fail closed rather than silently generating a basis. MikkTSpace-compatible tangent generation remains a separate future gate.

`MaterialAssetV1` now owns:
- `normalMap` as linear RGBA8;
- `normalWrapU/normalWrapV`;
- signed finite `normalScale`.

Mesh validation requires aligned normal/tangent/UV streams when a normal map is attached. Malformed tangent handedness, sRGB-labelled normal maps, nonfinite normal scale and unsupported UV-set selection fail transactionally.

## H1.0D.2 — native tangent frame and normal-mapped PBR

The versioned graphics RHI gained an opt-in authored tangent stream:
- slot/binding 4;
- float4 xyz + handedness;
- exact 16-byte stride;
- draw fails closed when a tangent-enabled pipeline has not bound the tangent stream.

The existing normal-matrix ABI remains unchanged for legacy pipelines. Normal-mapped pipelines opt into a **96-byte tangent-frame block** at the same b2 / Vulkan push offset 128 region:
- three inverse-transpose normal rows;
- three forward world-linear tangent rows;
- determinant sign carried in the tangent frame for mirrored transforms.

The CPU oracle `PackTangentFrameV1` / `PerturbNormalTangentSpaceV1` Gram-Schmidts the transformed tangent, constructs the bitangent from `cross(N,T) * tangent.w * determinantSign`, applies normal-map scale to tangent-space X/Y only, and normalizes the resulting perturbed normal.

Normal-mapped PBR uses a bounded five-resource material layout:
1. base-color Texture2D @3;
2. linear metallic/roughness Texture2D @4;
3. material UBO @5;
4. linear normal Texture2D @6;
5. environment Cube @7.

Base-color, metallic/roughness and normal textures each preserve independent U/V addressing. The renderer therefore uses a bounded 64-pipeline immutable sampler cross-product for this path. Legacy H1.0C materials continue to use their existing four-resource/16-pipeline path and do not require tangents.

## H1.0D.3 — vector-aware normal-map mip generation

Normal maps now receive their own deterministic mip policy rather than reusing the color-image filter. `BuildNormalMapMipChainRgba8V1`:

- requires a linear RGBA8 source;
- decodes RGB from [0,255] into signed tangent-space vectors;
- normalizes each contributing source vector before filtering;
- area-filters the full source footprint, including odd dimensions;
- renormalizes the averaged direction before re-encoding to RGBA8;
- keeps alpha as an ordinary linear area average;
- falls back deterministically to +Z if a footprint's vector sum collapses to zero;
- fails transactionally for malformed or non-linear sources.

The renderer's material upload path uses this vector-aware builder for `normalMap`, packs every generated level into one immutable staging allocation, uploads every mip with the existing per-mip Texture2D copy contract, and exposes the complete chain to native samplers. Base-color and metallic/roughness textures retain their existing color/data mip policies.

### Native D.3 mip proof

A 2x2 authored tangent-space normal texture containing +X, +Y, +Z and +Z reduces to **LOD1 (180,180,231)** after vector-aware filtering and renormalization. The native RHI test uploads the actual generated chain and explicitly samples LOD1:

- D3D12 normal LOD1: **(180,180,231)**.
- Vulkan normal LOD1: **(180,180,231)**.
- CPU generated LOD1: **(180,180,231)**.

The pre-existing ordinary color/data mip probe remains **(17,203,91)** on both APIs, proving that normal maps use a distinct vector policy rather than the color/data downsampler.

## Native acceptance evidence

The imported D.2 GLB fixture contains POSITION/NORMAL/TEXCOORD_0/TANGENT, sRGB base color, linear metallic/roughness, linear normal map and authored normal scale. The same fixture is tested under identity and reflected-X world transforms.

Exact native renderer results:
- D3D12 identity: **(22,0,23)**; CPU oracle **(22,0,23)**.
- Vulkan identity: **(22,0,23)**; CPU oracle **(22,0,23)**.
- CPU perturbed normal: approximately **(0.575086,-0.575086,0.581852)**.
- D3D12 reflected-X: **(0,0,0)**; CPU oracle **(0,0,0)**.
- Vulkan reflected-X: **(0,0,0)**; CPU oracle **(0,0,0)**.
- Reflected CPU normal: approximately **(-0.575086,-0.575086,0.581852)**.

The reflection case is the handedness/determinant proof: an implementation that ignores the mirrored transform sign does not satisfy the same TBN result.

Regression evidence remains exact:
- H1.0B.4 material scene: **(105,52,44)** on both APIs.
- H1.0B.5 Repeat/Repeat: **(96,162,61)** on both APIs.
- H1.0C.3 imported GLB: **(1,1,7)** on both APIs.
- H1.0D.3 generated normal-map LOD1: **(180,180,231)** on both APIs.

## Build and test acceptance

- Complete Release build: pass after one transient unrelated `rhi_d3d9_tests.obj` filesystem lock; the isolated target and immediate complete retry both passed.
- Complete Debug build: pass.
- Release CTest: **66/66 enabled passed**, 67 registered, one disabled `rhi_vulkan_igpu`.
- Debug CTest: **66/66 enabled passed**, 67 registered, one disabled `rhi_vulkan_igpu`.
- Full native D3D12 and Vulkan RHI executables pass in both configurations.
- Focused normal/TBN, GLB, material, vector-aware normal-mip and textured-PBR/RHI tests pass in both configurations.

No commit, push, repository visibility change or publication is implied by this milestone.
