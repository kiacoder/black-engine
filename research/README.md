# Black Engine research library

**Two roadmaps:** [Black Forge - development tasks](../docs/BLACK_FORGE_TASK_ROADMAP.md) and [Bug Towers - audit findings](../docs/PUBLIC_ISSUES.md). Keep task progress and bug status separate.

Browse [by domain](#research-by-domain) or [by benchmark](#benchmark-and-implementation-evidence). Use the [evidence vocabulary](#evidence-vocabulary) to interpret results and [current status](../docs/CURRENT_STATUS.md) to check what shipped in the source tree.

Two series use the same batch numbers. The [native importer milestone](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md) covers GLB, glTF, FBX, OBJ and MTL. The [scene interchange series](../wiki/Scene-Interchange-Production-Gates.md#evidence-by-batch) covers OpenUSD, Blender and Alembic. Cite the series and batch together.

## Native interchange lessons and reusable qualification (2026-12-22)

GLB, glTF, FBX, OBJ and MTL are complete at the owner-approved native importer milestone. Ten batches established the validated CPU reference, native GPU residency and ordinary Scene PBR shadow parity, .bchar v2 native glTF curves / FBX event-aware sampling, versioned storage, real Win32 bone-key/weight editability and a verified source-free package. Batch 10 passed 58/58 Windows archive entry checks, 18/18 native tests, 33/33 CPU cases on each OS, and both hosted CI workflows. Full-spec semantics, independent clean retail GUI and physical Linux graphics remain open.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)

**GPU skinning and playback evidence:** [Batch 6](../docs/BLACK_ASSET_INTERCHANGE_BATCH_06.md) verifies real RTX 4060 D3D12/Vulkan compute against CPU, imported FBX and GLB geometry and bounded native render readbacks.

**Skinning evidence:** [Batch 5 GLB/glTF CPU deformation](../docs/BLACK_ASSET_INTERCHANGE_BATCH_05.md) compares a genuine Blender rig with native posed mesh vertices. GPU and editor remain open.

**Research history:** [Black Engine development timeline](../docs/BLACK_ENGINE_HISTORY.md) · [Complete commit ledger](../docs/BLACK_ENGINE_COMMIT_LEDGER_2026-12-22.md).

**Batch 3 implementation evidence and limits:** [Essential 3D interchange](../docs/BLACK_ASSET_INTERCHANGE_BATCH_03.md).

**Batch 2 implementation and full coverage plan:** [Essential 3D interchange](../docs/BLACK_ASSET_INTERCHANGE_BATCH_02.md).

**Batch 1 implementation evidence:** [Essential static 3D interchange](../docs/BLACK_ASSET_INTERCHANGE_BATCH_01.md), with real Blender cross-format fixture and per-format boundaries.

**Asset research index:** [Black Asset Pipeline roadmap and primary references](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md); implementation qualification is separate from listed upstream formats.

**Cinematic workflow research:** [Camera planning from Blender to native capture](../docs/research/CAMERA_BLOCKING_RESEARCH_2026-12-21.md).

**AI authoring:** [Research map](../docs/research/AI_CREATOR_PRODUCTION_RESEARCH_MAP_2026-12-21.md) · [benchmark protocol](../docs/research/AI_CREATOR_BENCHMARK_PROTOCOL.md) · [source PDF manifest](../docs/research/ai-production-research-papers.json).

**Multimodal 3D authoring:** [AI Creator research](../docs/research/BLACK_ENGINE_AI_CREATOR_2026-12-21.md) covers text/image/audio input, editable 3D outputs, provider capabilities and repeatable prompt evaluations.


## Unreal Engine and production workflows (2026-12-21)

[Unreal 5.9 source review, five papers and issue studies](../docs/research/UNREAL_59_ENGINE_LESSONS_2026-12-21.md) · [two Unreal Sensei video transcripts reviewed](../docs/research/UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md) · [v1 acceptance gates](../docs/BLACK_ENGINE_V1_RELEASE_GATES.md). The manifests in [docs/research](../docs/research/) record pinned source paths and original downloads; they do not redistribute Epic code or papers.


For the current decisions behind the prototypes, see [From research to engine decisions](../docs/RESEARCH_TO_PRACTICE.md) and the [research atlas](../wiki/Repository-Research-Atlas.md). The archive below preserves what was known at each checkpoint.

## Playable application of the sky research (2026-12-20)

This preview uses a display-referred bake, bounded runtime warp and one shared art asset. It is distinct from aerosol scattering, depth-aware weather and planetary ray-march experiments. Existing source papers and dated results remain historical evidence.

[Project Horizon guide](../docs/PROJECT_HORIZON_CUMULUS_SKY.md)

The project's research notes, references and selected attachments are viewable in the public preview. Third-party sources retain their own terms. See the [public preview guide](../docs/PUBLIC_PREVIEW.md) for release scope.

## Second research wave - 2026-12-01

Deeper primary-source overview and experiment plans: [radiance transport and sparse probes](28-radiance-transport-deep-dive-2026-12-01.md), [2D vector/sprite rendering](29-2d-vector-rendering-and-sprite-pipeline-2026-12-01.md), [animation and generative models](30-creative-animation-and-generative-models-2026-12-01.md). Six new [CPU reference checks](experiments/frontier_reference_spikes.py), [measured results](experiments/frontier_reference_results_2026-12-01.json), and [implementation readiness](../docs/BLACK_ENGINE_RESEARCH_INTEGRATION_2026-12-01.md). Together with the first wave, 14 independent CPU suites pass; neither wave establishes new GPU runtime support.

---

## Creative and rendering research update - 2026-12-01

[Coverage registry](RESEARCH_COVERAGE_2026-12-01.md) tracks 91 reviewed research, documentation and benchmark candidates without marking production tasks complete. New original research notes: [3D/GPU frontiers](23-rendering-frontiers-2026-12-01.md), [Black Cinema and 2D](24-black-cinema-animation-2d-2026-12-01.md), [procedural modeling and AI](25-procedural-modeling-ai-2026-12-01.md), [platforms and production](26-platform-production-research-2026-12-01.md), [acceptance fixtures](27-acceptance-and-documentation-design-2026-12-01.md). [Standalone CPU experiments](experiments/creative_reference_spikes.py) and [results](experiments/creative_reference_results_2026-12-01.json) document eight passing reference checks. The coverage registry links its sources. The research is an initial feasibility review and does not replace future independent experiments.

---

## Research snapshot — 2026-11-29

November synthesis — [Project Horizon evidence and research directions](22-project-horizon-empirical-findings.md). [Current engine status](../docs/CURRENT_STATUS.md) and [active queue](../docs/NEXT.md) supersede older status text. Paper summaries retain their original dates. See the [Nanite](../wiki/Nanite-and-Virtualized-Geometry.md), [Lumen](../wiki/Lumen-Research-Guide.md) and [GigaVoxels](../wiki/GigaVoxels-DP-Research-Guide.md) guides for source-specific scope and comparison limits.

---

## Historical material (retained; not current status)

**2026-11-23 modular weather research direction:** Multiple interchangeable fog/cloud model families are an approved Black-Horizon architectural requirement. See [ADR](../docs/BLACK_HORIZON_MODULAR_WEATHER_ARCHITECTURE.md), [live implementation](../docs/CURRENT_STATUS.md) and [active research priority](../docs/NEXT.md). The H3.6A.1 prototype clouds and fog were **visually rejected** and remain an experimental reference, not an approved visual baseline. Existing research documents below retain their dated findings.


**Research map refreshed 2026-11-21:** New [Black-Horizon atmosphere/IBL/shadows/GI synthesis](21-black-horizon-v1-lighting-foundations.md) connects primary references to the implemented H0.1C.2 D3D12/Vulkan resource-binding work and Horizon One charter. Earlier papers/briefs remain dated evidence, not live implementation claims.

**Last curated:** 2026-11-21
**Purpose:** a research map, not a task backlog or session diary.

Research establishes what is known, what is only hypothesized, and what Black Engine should test. Implementation truth belongs in docs/CURRENT_STATUS.md. Active engineering priority belongs in docs/BACKEND_OPEN_TASKS.md. Historical session reports are archived under docs/archive/handoffs/ and are not linked here as current guidance.

## Start here

0. [Horizon One: lighting foundations, sky, IBL, shadows and GI](21-black-horizon-v1-lighting-foundations.md) — current, source-linked Black-Horizon v1 research-to-implementation map and explicit verified-vs-proposed boundaries.
1. [Black-Mesh product vision and completion contract](BLACK_MESH_VISION.md) — what the crown system must ultimately become and the gates that define completion.
2. [Black-Mesh consolidated findings](BLACK_MESH_FINDINGS.md) — current architectural conclusions, algorithmic distinctions, measured observations and open questions.
3. [Continuous LOD and GPU LOD atlas engineering record](20-black-mesh-continuous-lod.md) — simplification, error bounds, renderer-owned CPU runtime, persistent GPU LOD atlas preparation and next GPU integration steps.
4. [Black-Mesh Spike A](black-mesh-spike-a-cluster-builder.md) — deterministic lossless cluster building.
5. [Black-Mesh Spike B](black-mesh-spike-b-cluster-hierarchy.md) — conservative tree-shaped CPU cluster hierarchy.
6. [Black-Mesh Spike C CPU reference](black-mesh-spike-c-culling.md) — flat/hierarchy CPU oracle and the GPU path audit.
7. [Black-Mesh GPU implementation detail](black-mesh-spike-d-gpu-driven-culling.md) — D3D12/Vulkan hierarchy visibility, leaf culling, indirect draw and measurements. The filename retains the earlier working name “Spike D”; the formal milestone is Spike C.
8. [RHI compute/buffer contract proposal](black-mesh-rhi-compute-contract-proposal.md) — original design rationale and deferred Frame Graph buffer-resource proposal.
9. [Competitor intelligence](19-competitor-cheat-codes-unity-godot-unreal.md) — official-source synthesis across Unreal, Unity and Godot; suggestions are hypotheses until independently measured.

## Research by domain

| Files | Domain | Use |
|---|---|---|
| 01, 11 | Geometry virtualization and Nanite | Geometry architecture, hierarchy, cluster and raster questions |
| 02, 12, 14, 15, 21 | Dynamic GI, atmosphere, sky/IBL, Lumen, DDGI and occlusion | Black-Horizon v1 research, architecture dependencies and relevant shared data structures |
| 03, 18 | Memory and temporal upscaling | Residency constraints and Black-Upscale research |
| 04, 16, 17 | Wild-card geometry, GigaVoxels, advances archive | Frontier ideas, paper extraction and evidence catalogue |
| 05 | Physics and destruction | Black-Rupture research |
| 06 | Characters, skinning and IK | Character/animation research |
| 07 | Materials, textures and transparency | Material and residency architecture |
| 08 | Reflections, lights and post-processing | Lighting/rendering research |
| 09 | Shadows and terrain | Shared Black-Mesh / Black-Horizon opportunities |
| 10 | Audio and VFX | Audio fabric and Black-Matter research |
| 13 | Open questions and simplification | Research gaps and engineering cautions |

The numbered documents retain their original research numbering. Their numbers do not indicate implementation priority.

## Evidence vocabulary

- **Primary-source fact:** directly supported by a paper, official documentation, source presentation or measured public artifact.
- **Interpretation:** an engineering reading of the evidence; useful but not itself a benchmark.
- **Hypothesis:** a proposed Black Engine direction that still requires an independently authored spike.
- **Implemented:** source exists in this repository.
- **Tested:** automated correctness test passed.
- **Hardware-verified:** the relevant complete path executed on identified hardware.
- **Measured:** a reproducible observation with method, units, workload and raw capture.

Do not upgrade a hypothesis into a design decision because it appears in a ranked table. Do not call a feature hardware-verified from a CPU fixture.

## Benchmark and implementation evidence

- Raw benchmark captures and provenance: [docs/benchmarks/README.md](../docs/benchmarks/README.md).
- Current implementation and fresh Debug/Release test counts: [docs/CURRENT_STATUS.md](../docs/CURRENT_STATUS.md).
- Current prioritized work: [docs/BACKEND_OPEN_TASKS.md](../docs/BACKEND_OPEN_TASKS.md).
- One continuation point: [docs/NEXT.md](../docs/NEXT.md).

## Research maintenance rules

1. Add a research document only when it records a meaningful question, evidence set, synthesis or reproducible experiment.
2. A research report must separate facts, interpretation, hypothesis, implementation status and measured results.
3. Link raw records; do not copy or hand-edit benchmark rows.
4. Update BLACK_MESH_FINDINGS.md when a Black-Mesh experiment changes an architectural conclusion or closes a notable question.
5. Update docs/CURRENT_STATUS.md for implementation/test changes and docs/BACKEND_OPEN_TASKS.md when priorities or acceptance gates change.
6. Do not create another handoff report to repeat the status. Replace docs/NEXT.md.

## 2D physics follow-up (2026-12-17)

[Rigid-body physics evidence and roadmap](physics-rigid-body-roadmap-2026-12-17.md) links primary sources, local engineering decisions, and test/benchmark gates.

**Batch 4 implementation evidence:** [glTF/GLB transform animation](../docs/BLACK_ASSET_INTERCHANGE_BATCH_04.md).

- [Batch 7 native animation evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_07.md): matched actual CPU/GPU silhouettes, explicit transition and root checks, Blender face oracle and bounded crowd workloads.

- [Batch 8 PBR import and animation evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_08.md): same-device position/normal/tangent GPU streams, actual native lighting/shadows, independent import references, exact-source offline D3D12 startup and matched captures.

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

### Sensei environment workflow: implementation research (2026-12-23)

[Source audit and Black Engine transfer plan](../docs/research/SENSEI_ENVIRONMENT_WORKFLOW_AUDIT_2026-12-23.md) records the pinned workflow, reference/camera/object-mask comparisons, scoped transactions, geometry and material gates, bounded review loops, editable kit contracts and future benchmark acceptance criteria. These are research targets, not shipped features; scene-interchange qualification remains independent. No external generation was run.

## Research 31 — Nanite and virtualized geometry (2026-12-27)

Consolidates and extends [01 — geometry virtualization](01-geometry-virtualization-sota.md), [11 — Nanite deep dive](11-nanite-deep.md), and [20 — Black-Mesh continuous LOD](20-black-mesh-continuous-lod.md). The new synthesis separates public Epic facts, open implementation observations, measured Black Engine work, and recommendations. See [Research 31](31-nanite-deep-research-2026-12-27.md) and the [wiki guide](../wiki/Nanite-and-Virtualized-Geometry.md).

## Original deep-research reports (2026-12-27)

- [32 — Nanite and Virtualized Geometry: Engineering Research for Black Engine](32-nanite-virtualized-geometry-original-research-2026-12-27.md) — original 127-line report preserved verbatim from Downloads.
- [33 — State of the Art in Computer Graphics for Black Engine](33-next-generation-renderer-original-research-2026-12-27.md) — original 213-line report preserved verbatim from Downloads.

Wiki summaries: [Nanite and Virtualized Geometry](../wiki/Nanite-and-Virtualized-Geometry.md) and [State of the Art in Computer Graphics](../wiki/State-of-the-Art-Computer-Graphics.md). Research 31 is the additional Black-Mesh engineering synthesis; it is not a replacement for either original report.

## Unreal Sensei UE5.8 starter course — source-constrained engineering review (2026-12-30)

[Full 31-chapter Black Engine transfer study](../docs/research/UNREAL_SENSEI_UE58_FULL_COURSE_2026-12-30.md) and [wiki navigation](../wiki/Unreal-Sensei-UE58-Course-Research.md) analyze the actual 5:50:19 2026 course via creator-published chapter metadata, official Epic technology documentation, and Black Engine's current editor/renderer status. Includes exact seek links, provenance, independent qualification fixtures, risks, and a prioritized roadmap. **No claim of complete transcript or direct video playback.**
