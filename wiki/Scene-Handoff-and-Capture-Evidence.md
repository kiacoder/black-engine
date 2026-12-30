# Scene handoff and capture evidence

## December 2026 audit lesson

Project Horizon release d234696, package SHA, 151 entities/104 GLB models and 12 earlier Vulkan captures are distinct from later editor source f8fb86a. A gallery montage is stills, not gameplay footage. Verify package preflight and provenance separately from fresh physical rendering. [Retrospective](../docs/BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md).

Use this page to review an authored environment and cinematic shot without mistaking a research demonstration for supported engine functionality. The [full reference](../docs/research/SCENE_HANDOFF_AND_CAPTURE_EVIDENCE.md) contains the checked harness limits, import preflight, clock math, ffprobe commands and evidence template.

| First question | Go here |
| --- | --- |
| What should an asset owner deliver? | [Minimum handoff from Blender](../docs/research/SCENE_HANDOFF_AND_CAPTURE_EVIDENCE.md#minimum-handoff-from-blender) |
| What will the current native capture executable accept? | [Source-checked capture limits](../docs/research/SCENE_HANDOFF_AND_CAPTURE_EVIDENCE.md#what-the-capture-source-accepts) |
| Does the shot have enough samples and the intended duration? | [Camera sampling and picture review](../docs/research/SCENE_HANDOFF_AND_CAPTURE_EVIDENCE.md#camera-sampling-and-picture-review) |
| How do I confirm the actual file's frames, format and audio? | [Verify the encoded file](../docs/research/SCENE_HANDOFF_AND_CAPTURE_EVIDENCE.md#verify-the-encoded-file) |
| What did the two reference videos actually say? | [City assembly](../docs/research/UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md#full-caption-pass-opening-to-sign-off) and [camera blocking](../docs/research/CAMERA_BLOCKING_RESEARCH_2026-12-21.md#full-caption-pass-opening-to-sign-off) |

**Rule of thumb:** use fixed cameras to judge assets and fixed assets to judge cameras. Reject clipping and an unexpected cut independently. A preview is accepted against its own budget and playback requirements; a production runtime needs separate qualification.

## Native interchange lessons and reusable qualification (2026-12-22)

Format parse, inspect pose, independent authored curve oracles, actual native render capture and source-free runtime are different handoff acceptance checks. Use stable IDs and image comparisons with the same camera/mode, then package, verify, test independently.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

Related evidence · [Native importer milestone](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md#essential-native-import-milestone-complete-2026-12-22) · [Scene interchange reports by batch](Scene-Interchange-Production-Gates.md#evidence-by-batch)
