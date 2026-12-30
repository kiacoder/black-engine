# Essential 3D interchange

## Native interchange lessons and reusable qualification (2026-12-22)

GLB, glTF, FBX, OBJ and MTL are complete at the owner-approved native importer milestone. Ten batches established the validated CPU reference, native GPU residency and ordinary Scene PBR shadow parity, .bchar v2 native glTF curves / FBX event-aware sampling, versioned storage, real Win32 bone-key/weight editability and a verified source-free package. Batch 10 passed 58/58 Windows archive entry checks, 18/18 native tests, 33/33 CPU cases on each OS, and both hosted CI workflows. Full-spec semantics, independent clean retail GUI and physical Linux graphics remain open.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)

[Batch 1 technical report](../docs/BLACK_ASSET_INTERCHANGE_BATCH_01.md) records the first Windows and Linux CPU-proven static import slice: GLB 2.0, textual glTF 2.0, binary/ASCII FBX and OBJ with MTL. `black_asset_inspect` is the command-line validation entry point. The four Blender exports of one quad each produce 4 vertices, 2 triangles, 4 normals and 4 UVs with matched 2 x 1 m bounds. MTL remains a dependent material file rather than geometry.

Existing static PBR limits remain. FBX uses pinned, vendored ufbx 0.23.1, with no external file loads, one mesh/instance and one untextured material. OBJ can retain multiple material slots on the CPU but classic rendering is single-material. This does not imply full animation/scene import, GPU visual matching, editor or offline cooked launch.

[Black Asset Pipeline](Black-Asset-Pipeline.md) | [Material Import Checklist](Material-Import-Checklist.md)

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

Read the complete wiki mirrors: [Native Interchange Engineering Lessons](Native-Interchange-Engineering-Lessons.md) | [Importer Qualification Playbook](Importer-Qualification-Playbook.md) | [Asset Import and AI Authoring Transfer](Asset-Import-and-AI-Authoring-Transfer.md).

Related evidence · [Native import test history](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md#native-importer-evidence) · [Native importer milestone](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md#essential-native-import-milestone-complete-2026-12-22) · [Scene interchange reports by batch](Scene-Interchange-Production-Gates.md#evidence-by-batch)
