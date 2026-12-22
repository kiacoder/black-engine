# Procedural assets: validate the recipe and the result

A procedural model can be reproducible and still be invalid. A stable seed can recreate a leaf passing through a wall just as reliably as good geometry. Separate the recipe contract, the mesh invariants and scene placement. This guide draws from the [public modeling proposal](../research/25-procedural-modeling-ai-2026-12-01.md); it does not claim that a general SDK or AI integration is shipped.

| Layer | Validate before moving on |
|---|---|
| Recipe | Units, coordinate convention, identifiers, dependencies, finite numeric ranges, fixed seeds, and complexity budgets. |
| Mesh | Indices in bounds, valid winding, nondegenerate faces, UV coverage, material assignment, topology and intended seams. |
| Placement | Clearance against proxy shapes, transform and scale, visually meaningful silhouette, and contact with the scene. |
| Runtime | Triangle/material budgets, culling behavior, asset lifetime, repeatable import, and visual inspection at different distances. |

Use one asset to prove the whole chain. For a display, encode screen aspect ratio as an invariant, validate vertices in local coordinates, transform the display into the cabinet's placement frame, and test that the screen surface stays in front of the mount. A valid local mesh does not certify world placement.

Fine scratches, pores and weave belong in texture maps with stable UVs; add geometry when the detail changes silhouette, fit, deformability or meaningful shading at the intended distance. Keep generated and authored variants comparable by recording base and evaluated triangle counts, texture footprint, and a representative camera path. Do not give a creative generator arbitrary commands as an asset format; a bounded declarative recipe is easier to validate and reproduce.

Related: [Material import](Material-Import-Checklist.md), [glTF specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html), and [terrain and procedural worlds](Terrain-and-Procedural-Worlds.md).

## Native interchange lessons and reusable qualification (2026-12-22)

New importer/creator actions must preserve unrelated mesh/part/skin identity and materials, validate expected geometry, support undo and source-independent cook/play. Full AI-created asset generation and arbitrary topology edits are unproven.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)
