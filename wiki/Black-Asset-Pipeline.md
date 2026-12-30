# Black Asset Pipeline

## Native interchange lessons and reusable qualification (2026-12-22)

GLB, glTF, FBX, OBJ and MTL are complete at the owner-approved native importer milestone. Ten batches established the validated CPU reference, native GPU residency and ordinary Scene PBR shadow parity, .bchar v2 native glTF curves / FBX event-aware sampling, versioned storage, real Win32 bone-key/weight editability and a verified source-free package. Batch 10 passed 58/58 Windows archive entry checks, 18/18 native tests, 33/33 CPU cases on each OS, and both hosted CI workflows. Full-spec semantics, independent clean retail GUI and physical Linux graphics remain open.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)

The owner selected all 98 format/capability entries for future Black Engine development. The [canonical roadmap](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md) assigns each BAP-F ID and acceptance milestone; ten shared foundation tasks cover registry, adapters, portable representations, bounded import, transactions, Windows/Linux tests and AI/editor use.

M0 foundations; M1 core static assets and textures; M2 Blender/OpenUSD/Alembic and animation; M3 legacy and wide image/interchange formats; M4 professional source/CAD bridges; M5 scanning, terrain, special geometry and advanced materials. Batch 1 has a tested CPU static subset across the first three families; full feature and release gates are still open.

See [material import](Material-Import-Checklist.md), [textures](Textures-and-Sampling.md), [animation and pipelines](Animation-and-Asset-Pipelines.md), [AI Creator](AI-Creator-Research.md), and [v1 gates](../docs/BLACK_ENGINE_V1_RELEASE_GATES.md).

## Scene interchange Batch 2 (2026-12-22)

Batch 2 verified confined USD layer composition and multi-member layer-only USDZ; packed PBR and multi-object/mixed rigid+skin Blender conversion; native Alembic concave planar polygon/animated face-set partitions and one-open sequential cooking; explicit topology-compatible cache interpolation. Windows and WSL 36/36 selected engine regressions each, Windows 26/26 and Linux CPU 7/7 fresh-package checks; native Windows Vulkan/D3D12 proofs. All three format production rows remain open: rich source semantics, Linux authoring/graphics, isolation, large streaming and final CI gates. [Batch 2 detailed evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_02.md). [Production acceptance matrix](../docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

[Scene Interchange Batch 2](Scene-Interchange-Batch-2.md) | [Production acceptance matrix](Scene-Interchange-Production-Gates.md)

## Scene interchange Batch 3 (2026-12-22)

Batch 3 verifies bounded USD PreviewSurface PBR textures and layer+image USDZ bundles, eager local payloads with authored offset clocks, independent public and actual Blender-exported sources, and native material oracle. Windows/WSL 36/36 engine regressions each; Windows 39/39 and Linux CPU 10/10 fresh-package checks; USD versus independent glTF native rendered images differ only one RGB intensity in 11/614400 pixels. BAP-F004 remains open for broader semantics, editor, SDK/native route and security; .blend/Alembic rows remain open. [Batch 3 report](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_03.md). [Production acceptance matrix](../docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

[Scene Interchange Batch 3](Scene-Interchange-Batch-3.md)

Related evidence · [Native import test history](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md#native-importer-evidence) · [Native importer milestone](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md#essential-native-import-milestone-complete-2026-12-22) · [Scene interchange reports by batch](Scene-Interchange-Production-Gates.md#evidence-by-batch)
