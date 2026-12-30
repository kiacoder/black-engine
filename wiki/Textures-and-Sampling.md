# Texture sampling, mipmaps, and material inputs

**Future texture formats:** [Black Asset Pipeline](Black-Asset-Pipeline.md) tracks LDR/HDR, GPU containers/compression, layered/vector sources and CPU decode/transcode fallback.

**Reference article.** A texture filter estimates an average over the footprint of a screen sample in texture space. Bilinear filtering interpolates neighboring texels at one mip level. Trilinear filtering blends between the corresponding two levels. Anisotropic filtering attempts to use a footprint that better approximates an elongated view, such as a road receding toward the horizon. Increasing texture resolution cannot cure an incorrect footprint.

## Inspect the data path
Estimate derivatives of UV in screen pixels and scale by texture dimensions to obtain texel displacement. A square-footprint approximation may use the larger derivative length for mip level selection; elongated footprints need more directional information. Shader derivatives depend on nearby lanes; discontinuous UVs, divergent sampling, and manually computed procedural coordinates require care. Biasing towards sharper mips can make stills look better and motion worse.

Store base color and emissive with transfer handling as required by the material format. Use linear/data reads for normal maps or roughness. Decode tangent normals, repair the tangent basis if necessary, and normalize after blending. Mip generation for normal maps and alpha-tested foliage may need policies beyond naïve averaging. Compression changes channel precision, and decoding BC formats differently across paths invalidates A/B.

## Detail versus geometry
Reserve modeled topology for silhouette, deformation and real geometric visibility. For small scratches and fine weave, use a texture stack with clean UVs and appropriately scaled normals/roughness. Document texel density, texture units, UV channel and padding so lower levels behave correctly.

**Fixture:** one material receding into the distance, a grazing sweep, tiny alpha detail, a repeated UV seam, and a neutral normal-map control. Capture mip choices, internal resolution, texture footprint, frame sequence, and stable exposure. Evaluate image quality separately from the fetch and cache cost.

**Sources:** [Khronos glTF 2.0](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html), [PBRT texture filtering](https://pbr-book.org/4ed/Textures_and_Materials/Texture_Sampling_and_Antialiasing), [Filament PBR reference](https://google.github.io/filament/Filament.html).

## Next steps

Trace pixel addresses with [the row-stride lab](Lab-Texture-Row-Stride.md) or inspect [graphics memory layout](Memory-Layout-for-Graphics.md).

Compare explicit atlas borders and hardware sparse mappings in [Virtual textures](Virtual-Texturing-Research-Guide.md).

Use the [alpha-aware mip lab](Lab-Alpha-Aware-Mipmaps.md) to reproduce an edge color leak.

## Native interchange lessons and reusable qualification (2026-12-22)

Shared PNG/JPEG decoder paths have explicit bounds and semantics, not full-format qualification. Next image/container family must independently verify channels, alpha, encoding, UV/sample behavior, mipmaps, GPU upload and packaged runtime.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)

[Native import test history](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md#native-importer-evidence)
