# Material import: color, tangents, and glTF

**Future material formats:** [Black Asset Pipeline](Black-Asset-Pipeline.md) tracks glTF/MTL, USD networks, MaterialX, Substance and MDL with explicit limits.

A recognizable model loading with the wrong lighting is still a broken import. Test decoded inputs as well as beauty renders. This checklist describes glTF core metallic-roughness materials; extension features require their own support checks.

| Input | Interpretation | Quick test |
|---|---|---|
| Base color RGB | sRGB texture, decode before shading; multiply by factor in linear space | Compare mid-gray values with a known linear target |
| Base color alpha | Linear channel | Check edge coverage at half opacity |
| Metallic-roughness texture | Linear data; G is roughness, B is metallic | Set the channels to very different values |
| Occlusion texture | Linear data; R is occlusion | Verify its effect on indirect lighting |
| Normal texture | Linear data; map RGB to signed tangent-space components | Render a flat normal map, then one tilted toward a known tangent |
| Emissive RGB | sRGB texture, decode then combine with factor | Compare a known patch with exposure fixed |

## Normal and tangent mistakes

Transform normals correctly under nonuniform scaling. Build the bitangent from the normal, tangent and tangent handedness. A mirrored UV island can legitimately use a different handedness. Rotating a lit object while the normal map's details remain stuck in world space suggests the tangent basis is not being applied correctly. Before toggling a green-channel flip, verify the asset's stated convention.

## Alpha and color decisions

Opaque, mask, and blend materials require distinct behavior. Alpha cutoff for a mask is a coverage decision, while ordinary blended transparency needs an ordering strategy or a different technique. Keep scene-linear shading separate from display transfer and exposure. Use an unlit debug view to isolate texture interpretation from BRDF and environment lighting.

Primary source: [Khronos glTF 2.0 specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html). Related: [Materials and lighting](Materials-and-Lighting.md), [Color and HDR](Color-and-HDR.md).

## Native interchange lessons and reusable qualification (2026-12-22)

Preserve supported per-part material identity, color encoding, image dependencies, shared UV transforms and tangent signs from importer through cook/renderer. Unsupported divergent per-map transforms are refused; decoder success alone is not material fidelity.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)

Related evidence · [Native import test history](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md#native-importer-evidence) · [Native importer milestone](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md#essential-native-import-milestone-complete-2026-12-22) · [Scene interchange reports by batch](Scene-Interchange-Production-Gates.md#evidence-by-batch)
