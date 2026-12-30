# Animation, modeling, scene assets and cinematic timelines

**Selected future formats:** [Black Asset Pipeline](Black-Asset-Pipeline.md). Scene, skeleton, morph and cache semantics are qualified separately from static meshes.

**Shot production:** [Camera blocking and native capture](Camera-Blocking-and-Native-Capture.md). Motion authoring and capture validation are independent of skeletal runtime readiness.

**AI authoring research:** [Character/audio and editable-asset acceptance cases](../docs/research/AI_CREATOR_BENCHMARK_PROTOCOL.md). These do not imply skeletal runtime qualification.

## Separate clips, models and playable behavior

The [Unreal Sensei workflow review](../docs/research/UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md) describes separate model files, a shared asset contract, early engine imports and reused locomotion. Use those as process lessons, not proof of generated character controllers or a tested Black Engine integration.


**Reference article.** An animation pipeline links source art, asset import, rig evaluation, edits, capture and delivery. A rig skeleton specifies joint relationships; a skinned mesh includes which vertices are influenced by which joints, the weights, and the bind transforms. A blend shape changes mesh attributes locally; an animation channel may instead change node transforms or morph weights over time.

## Import and runtime
Choose one internal axis, scale, matrix convention and time unit. Convert once at import boundaries and test mirrored transforms, winding, bind-pose preservation, joint order and material texture channels. For skinning, work in a documented coordinate space and compare the bind pose against the original mesh. If a render buffer needs velocities, deformation must be evaluated at both the current and previous sample positions or marked invalid.

Keep identity stable across rename and save operations. An atlas manifest should retain each layer's role, size, anchor, color and alpha convention. Fine appearance belongs in maps with stable UVs; geometry should earn its cost through shape, shading or deformation. Record triangle counts by part and distinguish authored base mesh from evaluated render mesh.

## Timeline evidence
For scripted video inserts, separate timing data, camera, animation, narration and sound effects. Use explicit rational rates and frame ranges. A source-frame timestamp, a timeline-frame number and an audio-sample index are not interchangeable. On export, check that edited clips retain lip sync, subtitles remain accessible and typographic contrast survives compression. A still montage can expose geometry and typography defects but cannot certify motion or audio.

**Fixture:** same character at rest/wink/talk plus one camera cut, subtitle and audio cue. Verify deterministic random seed or timeline replay, coverage when the head turns, and visual continuity at the cut.

**Sources:** [Khronos glTF 2.0](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html), [OpenTimelineIO](https://opentimelineio.readthedocs.io/en/latest/), [Kiacoder's animation research](../research/30-creative-animation-and-generative-models-2026-12-01.md).

## Native interchange lessons and reusable qualification (2026-12-22)

Source pose, editor intent, cooked representation and resident draw are separate contracts. .bchar v2 carries exact supported native glTF curves; FBX event-aware sampling remains approximate for complex curves.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

Related evidence · [Native import test history](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md#native-importer-evidence) · [Native importer milestone](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md#essential-native-import-milestone-complete-2026-12-22) · [Scene interchange reports by batch](Scene-Interchange-Production-Gates.md#evidence-by-batch)
