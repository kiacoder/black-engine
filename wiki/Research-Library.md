# Graphics research library

**Import research:** [Black Asset Pipeline](Black-Asset-Pipeline.md) organizes selected future formats, sources and platform gates.

**Authoring evidence guide:** [Scene handoff and capture evidence](Scene-Handoff-and-Capture-Evidence.md).

**Cinematic authoring:** [Camera blocking and native capture](Camera-Blocking-and-Native-Capture.md).

**AI authoring:** [Creator research guide](AI-Creator-Research.md) and [source archive manifest](../docs/research/ai-production-research-papers.json).

For the wider AI Creator investigation, start with the [production research map](../docs/research/AI_CREATOR_PRODUCTION_RESEARCH_MAP_2026-12-21.md).

See also the [cabinet editability experiment](../docs/research/AI_CREATOR_CABINET_EDITABILITY_2026-12-21.md) for before-and-after evidence.

## Unreal 5.9 and authoring workflow study (2026-12-21)

Start with the [Unreal 5.9 playbook](Unreal-59-Research-Playbook.md) for source, paper and video guides plus the Black Engine v1 fixture.

For AI authoring, read the [MCP for Blender audit and Black Engine benchmark](../docs/research/BLENDER_MCP_BLACK_ENGINE_BENCHMARK_2026-12-21.md).


Use this library to follow an idea from a primary source to a Black Engine experiment. A citation establishes what a source reported; a checked-in implementation establishes that the code exists; a dated test establishes what passed on a specific fixture. None substitutes for the others.

| Read | Primary evidence | What to look for |
|---|---|---|
| [Lumen: hybrid tracing, caches and final gather](Lumen-Research-Guide.md) | SIGGRAPH 2022 course deck and notes, 199 PDF pages | Separate ray traversal, hit lighting and final gather |
| [GigaVoxels DP: schedule work around missing bricks](GigaVoxels-DP-Research-Guide.md) | ACM paper, 11 PDF pages | Cache residency, suspend/resume and GPU occupancy |
| [Virtual textures: indirection, borders and binding](Virtual-Texturing-Research-Guide.md) | HAL technical report, 14 PDF pages including archive cover | Measure steady-state sampling separately from mapping churn |
| [PSSR: design the math around the model](PSSR-Research-Guide.md) | SIGGRAPH 2026 presentation, 84 PDF pages | Separate reprojection from learned decisions and platform claims |
| [Black-Mesh: from source geometry to an LOD frontier](Black-Mesh-Research-Trace.md) | Project notes, C++ implementation and dated fixtures | Check ancestry, error, seams and submission separately |
| [Black-Horizon: from atmosphere math to scene evidence](Black-Horizon-Research-Trace.md) | Project notes, CPU reference, native shader and capture records | Validate one signal at a time; don't equate shadows, IBL and GI |

## Study routes

- **Rendering architecture:** [Geometry and visibility](Geometry-and-Visibility.md) → [GPU synchronization](GPU-Synchronization-and-Frame-Graphs.md) → [GigaVoxels DP](GigaVoxels-DP-Research-Guide.md).
- **Lighting:** [Monte Carlo light transport](Monte-Carlo-Light-Transport.md) → [Lumen](Lumen-Research-Guide.md) → [Black-Horizon evidence](Black-Horizon-Research-Trace.md).
- **Image quality:** [Textures and sampling](Textures-and-Sampling.md) → [Virtual textures](Virtual-Texturing-Research-Guide.md) → [Temporal debugging](Temporal-Debugging-Playbook.md) → [PSSR](PSSR-Research-Guide.md).
- **Production, animation and tools:** [Repository research atlas](Repository-Research-Atlas.md) links the project's public original records, including creative tools and profiling, not just its rasterizer.

## How this reading pass was done

Text was extracted across 308 PDF pages from four documents. For Lumen, the extracted material includes speaker notes. The PSSR source has speaker notes plus slide graphics; text extraction alone cannot establish details only shown in a diagram or video. Page ranges throughout this library are **one-based PDF page numbers**, not printed page numbers. Source-reported performance has not been independently reproduced here.

The original papers remain the source of record; these guides explain and compare them without republishing their figures. The [original research index](Original-Research-Index.md) remains available alongside the [research and inventions register](Research-and-Inventions.md).

See the [implementation evidence guide](Implementation-Evidence-Guide.md) for source-and-fixture walkthroughs and a fresh scoped build.

## Native interchange lessons and reusable qualification (2026-12-22)

GLB, glTF, FBX, OBJ and MTL are complete at the owner-approved native importer milestone. Ten batches established the validated CPU reference, native GPU residency and ordinary Scene PBR shadow parity, .bchar v2 native glTF curves / FBX event-aware sampling, versioned storage, real Win32 bone-key/weight editability and a verified source-free package. Batch 10 passed 58/58 Windows archive entry checks, 18/18 native tests, 33/33 CPU cases on each OS, and both hosted CI workflows. Full-spec semantics, independent clean retail GUI and physical Linux graphics remain open.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

Related evidence · [Native import test history](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md#native-importer-evidence) · [Native importer milestone](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md#essential-native-import-milestone-complete-2026-12-22) · [Scene interchange reports by batch](Scene-Interchange-Production-Gates.md#evidence-by-batch)
