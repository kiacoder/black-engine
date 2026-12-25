# Repository research atlas

## December 2026 audit lesson

The December audit retired verified duplicate generated shader representations without removing features, kept provenance and exact path/object budget checks, and reconciled current docs with dated history. Distinguish current tree size, historical pack size and measured transfer. [Retrospective](../docs/BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md).

## 2026-12-21: Unreal Engine and the Black Engine v1 loop

[Research playbook](Unreal-59-Research-Playbook.md) traces the separate evidence for renderer lifetime, pipeline warmup, asset cooking and editor transactions.


Black Engine's public repository contains literature notes, design proposals, source code and dated evidence. Read them in that order when investigating how a feature evolved. Start with [current public status](../docs/CURRENT_STATUS.md) for the checked-in scope; a historical milestone title alone cannot tell you what is qualified today.

| Track | Start at these public records | What not to infer |
|---|---|---|
| Geometry and scene submission | [Virtual geometry literature](../research/01-geometry-virtualization-sota.md), [Black-Mesh source trace](Black-Mesh-Research-Trace.md), [RHI compute contract](../research/black-mesh-rhi-compute-contract-proposal.md) | A geometry atlas is not a proof of out-of-core streaming. |
| Light and shadows | [Horizon evidence trace](Black-Horizon-Research-Trace.md), [dynamic GI literature](../research/02-dynamic-gi-sota.md), [shadows and terrain](../research/09-shadows-terrain.md) | Cached shadow visibility does not provide indirect lighting. |
| Radiance research | [DDGI reading](../research/15-ddgi-culling.md), [radiance intervals and sparse probes](../research/28-radiance-transport-deep-dive-2026-12-01.md) | A CPU reference or cited paper is not a native implementation. |
| Memory and reconstruction | [Memory and upscaler review](../research/03-memory-and-upscaling-sota.md), [Virtual textures](Virtual-Texturing-Research-Guide.md), [PSSR](PSSR-Research-Guide.md) | Lower sampling cost does not prove lower residency churn or lower end-to-end latency. |
| 2D and creators | [Vector and sprite pipeline](../research/29-2d-vector-rendering-and-sprite-pipeline-2026-12-01.md), [timeline design](Cinematic-Time-and-Reproducible-Export.md), [procedural asset design](Procedural-Asset-Validation.md) | Proposals and interchange examples do not imply a shipping editor. |
| Simulation, physics and audio | [Physics survey](../research/05-physics.md), [characters](../research/06-characters.md), [audio and VFX](../research/10-audio-vfx.md) | Surveys compare open questions; they establish no feature parity. |
| Platforms and validation | [Platform planning](../research/26-platform-production-research-2026-12-01.md), [acceptance design](../research/27-acceptance-and-documentation-design-2026-12-01.md), [benchmark methods](Validation-and-Benchmarks.md) | A fallback or design candidate is not verified on every vendor or browser. |

**Applied tracks:** [Shared sky](Shared-Sky-Playbook.md), [rigid-body physics](Physics-Experiments.md), and [engineering decisions](../docs/RESEARCH_TO_PRACTICE.md) summarize current uses without rewriting dated records.

## Look up dates and coverage

- [Public document inventory](Public-Document-Inventory.md) indexes tracked research, documentation and design Markdown as of this Wiki edition, including historical records. A link indicates discovery, not validation of everything in that document.
- [Original research index](Original-Research-Index.md) is the shorter editorial map. [Coverage ledger](../research/RESEARCH_COVERAGE_2026-12-01.md) reports work recorded at its own date.
- [Advances archive notes](../research/17-advances-archive-catalog.md) describe the 2006–2026 course inventory and acknowledge gaps from changing archive formats. A metadata record is not a read transcript; an empty extraction is not an empty year.

## Reader’s evidence checklist

1. **Literature:** Record edition and page or section. Keep authors' benchmarks separate from ours.
2. **Design:** State the problem, assumptions, alternatives, and what would make the preferred approach fail.
3. **Source:** Use the public tree or a pinned commit. Separate a code path from its active configuration.
4. **Validation:** Record hardware, driver, build, input, assertions and limitations. A proposed follow-up remains proposed until it runs.

Start with the [implementation evidence guide](Implementation-Evidence-Guide.md) to compare dated research with code and fresh test results.

## 2D physics follow-up (2026-12-17)

[Rigid-body evidence and roadmap](../research/physics-rigid-body-roadmap-2026-12-17.md) → [rotating contacts implementation and tests](../docs/2d/rigid_contacts2d.md). This is not a production 3D solver or a public release.

## Native interchange lessons and reusable qualification (2026-12-22)

Read retrospective for source contracts, chronology, negative tests and methods; playbook for next format; AI transfer for research-to-implementation benchmark design.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).
