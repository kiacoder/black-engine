# Kiacoder Graphics & Rendering Wiki

Start with [guided exercises](Learn.md) or browse [by question](#start-with-a-question). For implementation details, check [current status](../docs/CURRENT_STATUS.md). For worked examples, follow the [2D samples](2D-and-Vector-Rendering.md#engine-examples) or compare [scene import tests](Scene-Interchange-Production-Gates.md#evidence-by-batch).

## Black Echo spatial and environmental audio - 30 December 2026

[Black Echo audio](Black-Echo-Audio.md) describes the portable mixer, Windows endpoint, Scene bindings, room reverb and authored indoor/outdoor presets.

## GPU qualification - 30 December 2026

[Native terrain and shadow qualification](../docs/GPU_SHADOW_QUALIFICATION_2026-12-30.md) records 43/43 native checks, the final five-camera replay and the green published checkpoint. The [historical handoff](../docs/GPU_QUALIFICATION_HANDOFF_2026-12-30.md) preserves the earlier failures.

## Native level editor and portable projects — 29 December 2026

[Native Level Editor](Native-Level-Editor.md) explains the new source-only Windows authoring workflow, V5/V7/V8 formats, background save and opening, recovery, and exact fixture evidence. [Public benchmark register](../docs/PUBLIC_BENCHMARKS.md) · [public issue register](../docs/PUBLIC_ISSUES.md) · [Black Engine website and live CI](https://kiacoder.github.io/black-engine/).

## 24–25 December 2026: audit and engineering lessons

100/179 scoped audit remedies verified at [f8fb86a](https://github.com/kiacoder/black-engine/commit/f8fb86afa3c197a488843c3e8e46faa9ade8b6d8); GPU 35 and Core 44 carry over. A real Windows F2 Scene Editor, native framebuffer verification, 26/26 NVDA labels and active high contrast were qualified, and Project Horizon replaced Alpine as the current public preview. Read the [detailed retrospective](../docs/BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md) or [wiki summary](Audit-Repair-Retrospective-2026-12-25.md).

## Import a model or animation

Start with [supported 3D formats](Essential-3D-Interchange.md). For a rigged character, follow [skeletal animation and skinning](Skeletal-Animation-and-Skinning.md). Use the [native import test history](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md#native-importer-evidence) to find the test for each step.

GLB, glTF, FBX, OBJ and MTL are complete at the owner-approved native importer milestone. Ten batches established the validated CPU reference, native GPU residency and ordinary Scene PBR shadow parity, .bchar v2 native glTF curves / FBX event-aware sampling, versioned storage, real Win32 bone-key/weight editability and a verified source-free package. Batch 10 passed 58/58 Windows archive entry checks, 18/18 native tests, 33/33 CPU cases on each OS, and both hosted CI workflows. Full-spec semantics, independent clean retail GUI and physical Linux graphics remain open.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)

**Project history:** [Development History](Development-History.md) · [Full 288-commit ledger](../docs/BLACK_ENGINE_COMMIT_LEDGER_2026-12-22.md).

**Asset interoperability:** [Black Asset Pipeline](Black-Asset-Pipeline.md) links the 98 selected targets and cross-platform roadmap.

**Cinematics:** [Camera blocking and native capture](Camera-Blocking-and-Native-Capture.md).

**AI Creator:** [research navigator, verified control, and five benchmark cases](AI-Creator-Research.md).

## Unreal 5.9 lessons

[Research playbook](Unreal-59-Research-Playbook.md): what to test in Black Engine after studying Epic source, production failures and two environment/editor demonstrations.


## Research you can apply

- [Shared sky playbook](Shared-Sky-Playbook.md): tune the approved look, compare matched frames, and plan editor integration.
- [Physics experiments](Physics-Experiments.md): choose the right solver lane and test correctness, tick budgets, and regressions.
- [From research to engine decisions](../docs/RESEARCH_TO_PRACTICE.md): which findings changed the plan, and which claims are still unverified.

## Project notes: shared cumulus (2026-12-20)

The native demo is a local Vulkan preview, not a production weather renderer.

[Authorable cumulus sky](../docs/PROJECT_HORIZON_CUMULUS_SKY.md) · [Atmosphere and volumes](Atmosphere-and-Volumes.md) · [Case studies](Black-Engine-Case-Studies.md)

An independent technical reference for building and studying graphics systems: from the equations behind a pixel through real-time renderer architecture, asset production, and reproducible experiments. Black Engine is a worked example, not the boundary of the subject.

## Learn by building

Start with [Learn computers and graphics](Learn.md) for fifteen hands-on lessons and a capstone. You can run them without Black Engine.

Follow the [graphics workshop](Graphics-Workshop.md) for a guided sequence and a capstone that generates two reference images.

## Deeper reference

- **Math and visibility:** [Coordinate spaces](Coordinate-Spaces.md) and [Depth buffers](Depth-Buffers.md).
- **From bytes to frame:** [Memory layout](Memory-Layout-for-Graphics.md), [GPU synchronization and frame graphs](GPU-Synchronization-and-Frame-Graphs.md), and [Material import](Material-Import-Checklist.md).
- **Light and motion:** [Monte Carlo light transport](Monte-Carlo-Light-Transport.md) and [Temporal debugging](Temporal-Debugging-Playbook.md).
- **Find what broke:** [Rendering bug triage](Rendering-Bug-Triage.md) pairs visible symptoms with small test scenes.

## Start with a question

| If you want to understand… | Start here |
|---|---|
| How triangles become pixels | [Image formation](Image-Formation.md), [GPU architecture](GPU-Architecture.md) |
| How engines draw complex scenes | [Geometry and visibility](Geometry-and-Visibility.md), [Terrain and procedural worlds](Terrain-and-Procedural-Worlds.md) |
| Why surfaces, light and weather look the way they do | [PBR materials](Materials-and-Lighting.md), [Shadows](Shadows-and-Visibility.md), [GI](Global-Illumination.md), [Ray tracing](Ray-Tracing-and-Acceleration.md), [Textures](Textures-and-Sampling.md), [Atmosphere](Atmosphere-and-Volumes.md) |
| Why images ghost, shimmer, clip or look washed out | [Temporal reconstruction](Temporal-Reconstruction.md), [Color and HDR](Color-and-HDR.md) |
| How the same principles apply to art and video | [2D and vector rendering](2D-and-Vector-Rendering.md), [Animation and assets](Animation-and-Asset-Pipelines.md) |
| How to prove a change is better | [Validation and benchmarks](Validation-and-Benchmarks.md), [Research record template](Research-Record-Template.md) |

## Research library

Read the [source-by-source research guides](Research-Library.md) or use the [repository research atlas](Repository-Research-Atlas.md) to trace an idea from a paper to a public implementation or a dated test. The [public document inventory](Public-Document-Inventory.md) indexes the original material.

## Kiacoder's work

- [Research and inventions register](Research-and-Inventions.md): own designs, experiments, evidence class and open questions.
- [Original research index](Original-Research-Index.md): existing notes by topic, including negative findings and proposal tracks.
- [Black Engine case studies](Black-Engine-Case-Studies.md): measured examples with boundaries, not product claims.
- [Primary sources](Primary-Sources.md) and [glossary](Glossary.md).

## How to read and contribute

Reference articles explain general concepts and point to specifications, original papers and author presentations. Project findings report what was actually tested. A prototype, an accepted bounded milestone and a proposal are labeled separately. Measurements should include hardware, workload and a matching baseline; never substitute a screenshot for evidence it cannot provide.

This edition adds source-guided research, original experiment traces, and a public document inventory. Coverage of other topics varies by article. See [Contributing](../.github/CONTRIBUTING.md) to report an error or propose an article. Third-party sources retain their terms; the wiki links to them rather than rehosting papers or slides.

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

## Scene interchange geometry cache Batch 1 (2026-12-22)

BAP-F004 OpenUSD (.usd/.usda/.usdc/.usdz) has a working explicit pinned SDK bridge, F005 Blender (.blend) a trusted-local pinned Blender GLB-to-native cook bridge, and F006 Alembic (.abc) a working optional native C++ Ogawa SDK importer including changing topology. Shared .bgcache exact authored sample/previous-sample hold runtime, source-free Windows and Linux CPU packages; actual native Windows Vulkan and D3D12 ordinary PBR captures. Windows 18/18 fresh-package entry checks and Linux 5/5 passed locally. Full-format, Linux host Blender, native Linux graphical and production isolation/large streaming gates remain open; the three roadmap rows stay unchecked. [Technical evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_01.md).

[Scene interchange and geometry cache](Scene-Interchange-and-Geometry-Cache.md).

## Scene interchange Batch 2 (2026-12-22)

Batch 2 verified confined USD layer composition and multi-member layer-only USDZ; packed PBR and multi-object/mixed rigid+skin Blender conversion; native Alembic concave planar polygon/animated face-set partitions and one-open sequential cooking; explicit topology-compatible cache interpolation. Windows and WSL 36/36 selected engine regressions each, Windows 26/26 and Linux CPU 7/7 fresh-package checks; native Windows Vulkan/D3D12 proofs. All three format production rows remain open: rich source semantics, Linux authoring/graphics, isolation, large streaming and final CI gates. [Batch 2 detailed evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_02.md). [Production acceptance matrix](../docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

[Scene Interchange Batch 2](Scene-Interchange-Batch-2.md) | [Production acceptance matrix](Scene-Interchange-Production-Gates.md)

## Scene interchange Batch 3 (2026-12-22)

Batch 3 verifies bounded USD PreviewSurface PBR textures and layer+image USDZ bundles, eager local payloads with authored offset clocks, independent public and actual Blender-exported sources, and native material oracle. Windows/WSL 36/36 engine regressions each; Windows 39/39 and Linux CPU 10/10 fresh-package checks; USD versus independent glTF native rendered images differ only one RGB intensity in 11/614400 pixels. BAP-F004 remains open for broader semantics, editor, SDK/native route and security; .blend/Alembic rows remain open. [Batch 3 report](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_03.md). [Production acceptance matrix](../docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

[Scene Interchange Batch 3](Scene-Interchange-Batch-3.md)

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

### Sensei environment workflow: implementation research (2026-12-23)

[Source audit and Black Engine transfer plan](Sensei-Environment-Workflow.md) records the pinned workflow, reference/camera/object-mask comparisons, scoped transactions, geometry and material gates, bounded review loops, editable kit contracts and future benchmark acceptance criteria. These are research targets, not shipped features; scene-interchange qualification remains independent. No external generation was run.

## Nanite and virtualized geometry (2026-12-27)

[**Nanite and virtualized geometry**](Nanite-and-Virtualized-Geometry.md) explains the complete virtualized-geometry pipeline and separates Epic's public architecture from Black Engine's own implementation. The detailed [Research 31 synthesis](../research/31-nanite-deep-research-2026-12-27.md) consolidates the earlier geometry-virtualization and Nanite deep-dive records with Black-Mesh's continuous LOD engineering record. It includes a staged roadmap, RHI implications, streaming and raster/material design, benchmark telemetry, source links, and explicit limits on parity claims.

## Computer graphics state of the art (2026-12-27)

[**State of the Art in Computer Graphics**](State-of-the-Art-Computer-Graphics.md) summarizes the second original deep-research report: real-time/path tracing, neural rendering and reconstruction, Slang and MaterialX, OpenUSD/glTF, GPU APIs, profiling, and a prioritized opportunity map. The complete original is preserved at [Research 33](../research/33-next-generation-renderer-original-research-2026-12-27.md).

[**Nanite and Virtualized Geometry**](Nanite-and-Virtualized-Geometry.md) now links to the original Nanite-specific report at [Research 32](../research/32-nanite-virtualized-geometry-original-research-2026-12-27.md), alongside the Black-Mesh synthesis in [Research 31](../research/31-nanite-deep-research-2026-12-27.md).

## Unreal Sensei UE5.8 full-course engineering research (2026-12-30)

[**Unreal Sensei 2026 UE5.8 starter course — Black Engine transfer**](Unreal-Sensei-UE58-Course-Research.md): a chapter-by-chapter, source-constrained engineering guide to the 5:50:19 tutorial, including materials, Black Horizon lighting, terrain, foliage, Black-Mesh/Nanite, gameplay Blueprints, AI/MCP and generated C++, and a modular castle-to-playable-game workflow. [Detailed 31-chapter report and acceptance roadmap](../docs/research/UNREAL_SENSEI_UE58_FULL_COURSE_2026-12-30.md). The video's complete transcript and frames were inaccessible; the study preserves that evidence limitation explicitly.
