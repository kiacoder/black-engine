# Batch 9 plan: V1 asset import and animation production acceptance

**Status: implementation and scoped qualification recorded. Full-format and engine-wide acceptance remain open.** See [Batch 9 evidence](BLACK_ASSET_INTERCHANGE_BATCH_09.md). Batch 8 implements major native import and actual Scene PBR animation improvements; see [evidence](BLACK_ASSET_INTERCHANGE_BATCH_08.md). Batch 9 is the final planned consolidation and qualification batch for this feature family. It must not be declared complete until the following testable gates pass for the declared production profile.

## Work package A — asset representation, cook and packaging

- Version the serialized asset schema: 8-influence second pair, morph position/normal/tangent streams, node/rig/clip identities, UV/material/texture references, source units and transforms. Old readers must reject newer incompatible formats explicitly rather than drop attributes. Preserve 4-influence/v1/v2 read compatibility through controlled migration.
- Deterministic cook/uncook roundtrip fixtures retaining every accepted stream, skeleton hierarchy, keyframe/weight, material and texture encoding. Atomically reimport and recook; failure preserves last valid data. Check full source hash, dependent-file hashes, format/version, options and bounds.
- Add a packaged native character test app and CLI that can load cooked assets without Blender, source FBX/GLB/OBJ or authoring dependencies. Verify both render backends, CPU fallback, keyboard transitions, weighted morph and shadow output.

## Work package B — editor and runtime lifecycle

- Native editor-facing immutable asset identities, selection, inspector metadata, animation state/clip scrub, morph sliders, root-motion controls, transactional undo/redo, save/reopen, deterministic scene reload and visual verification.
- GPU Scene lifecycle qualification: persistent per-entity bindings, two independent instances of one authored mesh, explicit replace/clear, missing stale owners, device resize, teardown/recreation and resource/memory pressure. Preserve CPU fallback as an explicit path.
- Define PBR profile scope and implement missing modes when necessary (transparency, alpha coverage, lighting, dynamic bounds, shadows, render integration). Advanced GI/temporal/Black-Mesh modes must be independently qualified rather than inferred from the ordinary animation path.

## Work package C — format capability matrix

| Format | Batch 8 verified scope | Batch 9 acceptance targets / constraints |
| --- | --- | --- |
| GLB/glTF | Polygonal native mesh/material, core TRS animation, 8-slot LBS, core morphs and KHR_mesh_quantization subset | Representative external and embedded assets, common remaining extensions, skin/clip/material roundtrip, UV/material capability gaps; explicitly reject required unsupported extensions. |
| FBX | Static/native skeletal, 8 influences, textured rig + standalone/combined blendshape, in-between key sampling | Independent exporter/version fixtures, textured normal/emissive + material cases, transform/pivot/animation variants, exact accepted skin/morph semantics. Alternate deformers, >8 weights, caches and unsupported texture transforms must not be silently dropped. |
| OBJ/MTL | Polygon/concave topology, object/groups, materials, mirrored tangent basis, RGB normal and alpha maps | Representative independent files and export variants, remaining texture-map options and explicit unsupported free-form/scalar bump/legacy shading semantics. |
| Cross-format | Native CPU data and actual GPU Scene PBR on Windows | Cross-format cooked equivalence for supported semantics, editable scene representation and offline game launch; source semantics outside the V1 profile are reported before acceptance. |

License-review the independent corpus and retain attribution; do not imply that official or proprietary format-wide conformance is certified merely from selected fixtures. Full format-spec support for every extension/free-form feature is distinct from a production-ready declared profile.

## Work package D — acceptance

- Both local Windows and Linux test suites, hosted Windows MSVC/GCC/Clang, actual Windows Vulkan/D3D12 render and physical Linux Vulkan native app if supported and available, explicit CPU-only Linux status until verified. Software X11/Wayland smoke is not physical GPU rendering.
- Compare CPU/GPU captures plus meaningful per-vertex/weight/texture/shadow validation and actual frame/resource metrics. Measure error before setting tolerance, run repeated cases, publish exact commit and reproducibility instructions.
- All acceptance rows must be green or labeled explicitly unsupported in the declared release profile. Unresolved *required* capabilities block production-ready sign-off. Do not mark the 98-format roadmap complete; this milestone concerns the five selected essential interchange extensions only.

Batch 9 may need multiple iterations. Its name is not evidence that a gate passed.

## Native interchange lessons and reusable qualification (2026-12-22)

This plan was implemented over Batches 9 and 10; the native importer milestone is closed. Review the current evidence and the remaining broader specification/platform gates, rather than treating the original plan as an outstanding native milestone.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)
