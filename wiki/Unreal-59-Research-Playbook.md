# What Unreal 5.9 teaches Black Engine

**Black Engine follow-up:** [AI Creator research and copy-ready prompts](../docs/research/BLACK_ENGINE_AI_CREATOR_2026-12-21.md) turn the demo workflows into a bounded implementation and comparison plan.


A source-guided study and two creator transcript reviews, not an Unreal benchmark or parity promise. Read the [detailed source and papers study](../docs/research/UNREAL_59_ENGINE_LESSONS_2026-12-21.md), [timestamped video review](../docs/research/UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md), and [proposed v1 release gates](../docs/BLACK_ENGINE_V1_RELEASE_GATES.md).

| Lesson | Evidence to ask for |
| --- | --- |
| Make resource ownership visible. | A frame-graph dump and a no-alias comparison across resize and in-flight frames. See [FrameGraph evidence](Frame-Graph-Evidence.md). |
| One descriptor for PSO warmup and first draw. | A cold run that can name the field or pipeline responsible for each miss. Repeat after unload/reattach in a packaged build. |
| Separate editing history from durable state. | Save/reopen after undo, schema rename, interrupted write or partial deletion. Keep a last good package. |
| Share conventions, not a simultaneous .blend edit. | Stable source IDs and author-owned asset files with consistent scale, axes, pivots, materials and collision proxies. Compare a render and a playable build. |
| Give the editor an inspectable interface before adding a canvas or agents. | Read a normalized scene view, validate a dry-run diff, commit through the same editor operation, undo it. |
| Count workflows, not generated lines. | Import → edit → save/reopen → cook → standalone playtest from a clean directory. |

Start with the three-object neutral scene. Keep GPU and external services optional, visual references rights-aware, and private game assets outside the public engine. Neither a sponsor-supported render test nor an experimental Unreal feature qualifies a Black Engine backend.

## Native interchange lessons and reusable qualification (2026-12-22)

Batch 9/10 source-independent cooked assets, versioned editor transactions, dependency/manifest checks, and native capture evidence instantiate earlier research lessons. These are Black Engine verified subsets and not an Unreal parity claim.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).
