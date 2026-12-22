# Physically based materials and direct lighting

**Reference article.** A BRDF describes how a surface scatters incident light into an outgoing direction. It is not a color swatch. Reflected radiance is an integral of incoming radiance times the BRDF and the projected-area cosine. An engine approximates that integral differently for point lights, area emitters, environments and indirect light.

## Practical metallic-roughness contract
Specify linear values for lighting, but decode sRGB-authored base-color and emissive channels where the interchange format says so. Read quantities such as roughness, metallic and occlusion as data; applying sRGB decoding changes the material. Distinguish a UI roughness slider from the microfacet distribution's alpha: the remapping is a shader contract, not universal.

In a common microfacet BRDF, D describes microfacet normal distribution, G models masking and shadowing, and F models Fresnel reflection. Specular approximations can trade accuracy for speed, but apply the same convention in analytic lights and IBL if you want highlights that agree. IBL prefiltering is only physically meaningful when the lookup convention matches roughness, sampling and the chosen BRDF. A tangent-space normal map changes the shading normal, not the silhouette or the true surface normal used by every geometric test. Mirror handling and tangent handedness need authored tests.

## How to scale direct lighting
Forward shading evaluates lights while drawing geometry. Deferred shading stores a G-buffer and shades it later; it costs bandwidth and needs a separate strategy for transparency. Tiled or clustered lists reduce the light candidates. A false positive in a conservative list wastes work; a false negative silently drops light. As lights overlap, fewer candidates do not guarantee less end-to-end time because list generation, upload, occupancy and memory access can dominate.

**Reference fixture:** equal-exposure roughness and metallic ramps plus a point light at known distances, a grazing highlight, and a neutral environment. A/B the optimized path against brute-force at identical transforms and exposure. Compare HDR buffers before tone mapping.

**Sources:** [Filament's PBR reference](https://google.github.io/filament/Filament.html), [glTF material specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html), [PBRT 4e](https://pbr-book.org/4ed/contents).

## Native interchange lessons and reusable qualification (2026-12-22)

Batch 8-10 measured actual native Scene ordinary PBR plus sun and point shadow tests. Distinguish alpha/map representation from renderer coverage and independent UV/HDR or advanced material support.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)
