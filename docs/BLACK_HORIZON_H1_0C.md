# Horizon One H1.0C — GLB, PNG and metallic-roughness ingress

**Historical importer scope.** The restrictions and next steps below apply to the November 22 build. The [current glTF reader](../engine/gltf_import.cpp) handles bounded sparse accessors and uses the [JPEG decoder](../engine/jpeg_image.h). See [import tests](../tests/gltf_import_tests.cpp) and [later format qualification](BLACK_ASSET_PIPELINE_ROADMAP.md#native-importer-evidence) before deciding whether a particular asset is supported.

**Date:** 2026-11-22
**State:** H1.0C.1 through H1.0C.3 are implemented and native-D3D12/Vulkan accepted.
**Previous:** [H1.0B](BLACK_HORIZON_H1_0B.md).
**Next:** tangent-space normal-map ingress/material completeness, then AO/emissive/alpha/double-sided policy and physically filtered IBL/sky/sun.

## H1.0C.1 — strict first-party GLB static ingress

Black Engine now imports a bounded GLB 2.0 subset without weakening the existing OBJ/Black-Mesh contracts: one TRIANGLES primitive, indexed POSITION, optional NORMAL and TEXCOORD_0, metallic-roughness factors, sampler wrap metadata and embedded image.bufferView references. Unsupported sparse accessors, external/data URIs, transforms, multi-primitive/material-table cases, mirrored repeat and compression/texture-transform extensions fail closed and transactionally.

## H1.0C.2 — first-party embedded PNG decode

The embedded-image path owns encoded bytes and decodes supported PNG into tightly packed immutable RGBA8 material images. The bounded decoder validates PNG CRC32 and zlib Adler32, supports stored/fixed/dynamic DEFLATE, all five scanline filters and supported 8-bit grayscale/RGB/indexed/gray-alpha/RGBA modes. Base-color PNG bytes enter MaterialAssetV1 as sRGB; JPEG remains deliberately unsupported.

A real imported GLB was rendered through Renderer::Render on native D3D12 and Vulkan, proving that source-file lifetime is no longer needed after import.

## H1.0C.3 — packed metallic/roughness texture

MaterialAssetV1 now carries an optional linear metallicRoughness image plus independent U/V sampler modes. glTF semantics are preserved exactly: **G = roughness, B = metallic**, with texture channels multiplying the authored scalar factors. Authored roughness factor 0 remains valid; the 0.045 GGX numerical floor is applied only after texture/factor multiplication at BRDF evaluation.

The versioned RHI gained a bounded four-resource PBR layout: base-color Texture2D, metallic/roughness Texture2D, material UBO and environment Cube. D3D12/Vulkan descriptor snapshot paths support the additional typed image while retaining the previous three-resource layouts. Renderer material caching owns both textures and uses a linear white fallback when no metallic/roughness map is authored. Independent base/MR Repeat/Clamp addressing is represented by 16 immutable pipeline variants.

## Native acceptance evidence

The imported GLB fixture deliberately reuses one PNG as two differently interpreted resources: base color is sRGB-decoded while the metallic/roughness copy remains linear, with different sampler modes. At the sampled texel, roughness is 0.8*(20/255) and metallic is 0.7*(30/255).

- D3D12 imported GLB HDR center: **(1,1,7)**; CPU oracle **(1,1,7)**.
- Vulkan imported GLB HDR center: **(1,1,7)**; CPU oracle **(1,1,7)**.
- Existing B.4 material scene remains **(105,52,44)** on both APIs.
- Existing B.5 Repeat/Repeat scene remains **(96,162,61)** on both APIs.
- Existing varying-UV proof remains **(129,132,86)** and explicit LOD1 remains **(17,203,91)**.
- Full native D3D12 and Vulkan backend executables pass in both Debug and Release after the four-resource change.
- Focused GLB, material-asset and textured-PBR CPU tests pass in both Debug and Release.

During C.3 validation, Vulkan initially produced a near-but-not-exact pixel because the runtime intentionally uses checked-in build-time SPIR-V. Regenerating and validating the fragment SPIR-V from the updated GLSL restored byte-exact D3D12/Vulkan parity; tolerance was not relaxed.

The existing Windows Vulkan renderer teardown/reinitialization quirk is still isolated by running material acceptance in a fresh `vulkan-material` process. It is a harness/device-lifetime issue, not accepted as rendering evidence.

## Remaining material scope

Normal/tangent maps, occlusion, emissive, alpha mask/blend, double-sided policy, anisotropic filtering, broader glTF image/primitive support, filtered diffuse/specular IBL, procedural atmosphere/sky/sun, shadows and Black-Mesh material parity remain open.

No commit, push, repository visibility change or publication is implied by this milestone.
