# Material import: color, tangents, and glTF

**Batch 6:** [FBX rig, GPU skinning and live character preview](Skeletal-Animation-and-Skinning.md). Native RTX 4060 Vulkan/D3D12 compute and renderer readback tested; zero-copy and full qualification remain open.

**Batch 5:** [Skeletal Animation and Skinning](Skeletal-Animation-and-Skinning.md) adds native CPU GLB/glTF joint-driven deformation validated against Blender. GPU/FBX skeletal playback and morphs remain open.

**Batch 3:** [Native expanded importer evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_03.md) adds sparse GLB/glTF, OBJ shading/object groups, FBX tangent/material/motion and JPEG; full animation and rendering still unqualified.

**Batch 2:** [Essential 3D interchange](Essential-3D-Interchange.md) now includes expanded static parts and material ingest, with the full feature checklist remaining open.

**Implemented Batch 1:** [Essential 3D interchange](Essential-3D-Interchange.md) documents the Windows/Linux tested static CPU subset for GLB/glTF, FBX and OBJ/MTL and separates remaining visual/editor/runtime gates.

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

**Batch 4:** [Native GLB/glTF transform motion](../docs/BLACK_ASSET_INTERCHANGE_BATCH_04.md) samples LINEAR, STEP and CUBICSPLINE CPU poses from original files; editable rigs, skinning, morphs and visual/cook acceptance remain open.

**Batch 7:** [Resident GPU animation, state graph, root translation and core glTF morphs](../docs/BLACK_ASSET_INTERCHANGE_BATCH_07.md). Native flat preview and portable CPU checks; full qualification remains open.

**Batch 8:** [Scene GPU PBR animation and format fidelity](../docs/BLACK_ASSET_INTERCHANGE_BATCH_08.md). [Batch 9 production acceptance](../docs/BLACK_ASSET_INTERCHANGE_BATCH_09_PLAN.md) is qualified for the bounded runtime profile below; broader acceptance remains open.

## Batch 9 asset runtime qualification (2026-12-22)

Native cooked .bchar static/animated assets, BSX v3 eight-influence storage, native Win32 character inspector, per-actor GPU residency lifecycle and licensed interchange corpus now have scoped acceptance evidence. The 11-asset offline Windows package passed 46/46 entry checks on RTX 4060 Vulkan/Direct3D 12 CPU/GPU paths; the identical cooked assets passed Linux CPU playback. Full format conformance, arbitrary source curves, full rig/mesh authoring, advanced animated render modes, clean-machine packaging and physical Linux graphics remain open. BAP-F001/F002/F003 are not marked fully complete. See [Batch 9 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_09.md).

## Batch 10: asset production qualification (2026-12-22)

Cooked .bchar v2 preserves supported native glTF curves exactly (v1 reader compatibility); FBX adds authored event/STEP boundary sampling and mixed rigid/skinned geometry. Core UV1 and shared OBJ/MTL material UV transforms expanded; native inspector now supports additive existing-bone TRS keys, numeric normalized vertex weights, clip transitions and persistent undo/redo. Static CRT, independent Fox GLB, dense 32-actor Scene PBR tests and source-independent offline archive verification were added. Windows and Linux CPU/headless suites are green; full specification coverage, rig/topology/paint-brush authoring, diverse clean retail GUI and physical Linux GPU remain unqualified. See [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md).

## Essential native import milestone: COMPLETE (2026-12-22)

Owner marked the five essential extensions complete for their **verified native importer/runtime profile** after Batch 10. BAP-F001, F002 and F003 are closed at this milestone (three grouped roadmap entries, five unique file extensions); not a certification of every vendor extension or production-ready engine as a whole.

| Extension | Native scope | Milestone |
| --- | --- | --- |
| `.glb` | Binary glTF static meshes, materials, rig/morph animation and native curves | Complete |
| `.gltf` | JSON glTF and supported dependencies, same declared native rig/material profile | Complete |
| `.fbx` | Supported native binary/ASCII rigid and skeletal assets, textures, morphs, event-aware cooked animation | Complete |
| `.obj` | Native polygon mesh, UV/normal/tangent and material partitions | Complete |
| `.mtl` | Native supported material definitions, image maps, shared planar UV transforms | Complete |

Evidence: [Batch 10](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md), 58/58 fresh-package checks, 18/18 native tests, 33/33 CPU on each OS, 13 cooked assets, [Windows CI](https://github.com/kiacoder/black-engine/actions/runs/51086097327) and [Linux CI](https://github.com/kiacoder/black-engine/actions/runs/51086097533) both green on `65197e3`. Windows native Vulkan/D3D12 ordinary PBR CPU/GPU; Linux portable CPU/headless. Full-format conformance, unsupported advanced material/FBX/OBJ semantics, clean retail GUI and physical Linux GPU remain separately tracked. BAP-F095 and F098 are broader material coverage tasks and stay open; the supported MTL/glTF material importer itself is included in this completed milestone.

## Native interchange lessons and reusable qualification (2026-12-22)

Preserve supported per-part material identity, color encoding, image dependencies, shared UV transforms and tangent signs from importer through cook/renderer. Unsupported divergent per-map transforms are refused; decoder success alone is not material fidelity.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)
