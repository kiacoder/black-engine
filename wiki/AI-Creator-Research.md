# Black Engine AI Creator research

**AI asset handoff:** [Black Asset Pipeline](Black-Asset-Pipeline.md) records future formats. AI and editor share validated import preview, commit, undo and diagnostics.

**Authoring workflow:** [Camera blocking and native capture](Camera-Blocking-and-Native-Capture.md).

Black Engine is researching editable, testable 3D authoring from text, images and audio. There is no integrated AI Creator, multimodal provider, or shipped AI runtime in this checkpoint.

## Start here

- [Production research map](../docs/research/AI_CREATOR_PRODUCTION_RESEARCH_MAP_2026-12-21.md): geometry, PBR materials, scenes, animation/audio, editor safety, engine compatibility and play.
- [Benchmark protocol](../docs/research/AI_CREATOR_BENCHMARK_PROTOCOL.md): measurable acceptance for the modular kit, organic prop, three-room layout, audio-timed clip and offline game.
- [Blender MCP audit](../docs/research/BLENDER_MCP_BLACK_ENGINE_BENCHMARK_2026-12-21.md): live tools, visual feedback, editor ownership and engine handoff.
- [Unreal 5.9 research playbook](Unreal-59-Research-Playbook.md): public source review, practical design lessons and release gates.

## What has been verified

The scripted cabinet control in Blender 5.2.2 changed only the handle among 22 tracked records, reopened from disk, and detected four intentionally wrong edits. The hinge clearance check used 72 sampled frames and yielded the same 8 mm conservative separation before and after. Neither a real model nor a native gameplay loop ran. The [fixture report and comparison](../docs/research/AI_CREATOR_CABINET_EDITABILITY_2026-12-21.md) explain reproducibility.

The engine has a narrow static GLB importer and a separate headless sky settings inspector with bounded undo/redo. Those are building blocks, not proof of skeletal animation, AI providers, transacted scene editing or a full editor. [Implementation status](../docs/CURRENT_STATUS.md)

## Rule for comparing tools

Keep references and cameras fixed, but compare more than images. Measure edits that preserve unrelated state, human rework, importer outcomes and offline play. Do not select a provider or scene format before those distinctions are visible in actual results.

## Native interchange lessons and reusable qualification (2026-12-22)

Imported stable identities, existing-rig key/weight/morph edit controls and offline package tests are now measurable acceptance slices for future AI tools; no multimodal provider/general scene/model/game generator is implied.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

### Sensei environment workflow: implementation research (2026-12-23)

[Source audit and Black Engine transfer plan](Sensei-Environment-Workflow.md) records the pinned workflow, reference/camera/object-mask comparisons, scoped transactions, geometry and material gates, bounded review loops, editable kit contracts and future benchmark acceptance criteria. These are research targets, not shipped features; scene-interchange qualification remains independent. No external generation was run.

Related evidence · [Native import test history](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md#native-importer-evidence) · [Native importer milestone](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md#essential-native-import-milestone-complete-2026-12-22) · [Scene interchange reports by batch](Scene-Interchange-Production-Gates.md#evidence-by-batch)
