# From research to engine decisions

**Asset research:** [Black Asset Pipeline](BLACK_ASSET_PIPELINE_ROADMAP.md) covers registry, adapters, provenance, source/cooked separation and staged acceptance.

**Before the first native cut:** use the [handoff and capture reference](research/SCENE_HANDOFF_AND_CAPTURE_EVIDENCE.md) to separate specifications, code limits, artifact measurements and unrun tests.

**From both videos:** lock scale and assigned files first; lock rough motion and framing second. Pair the [city authoring checklist](research/UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md#full-caption-pass-opening-to-sign-off) with the [camera negative controls](research/CAMERA_BLOCKING_RESEARCH_2026-12-21.md#full-caption-pass-opening-to-sign-off) before adding final looks.

**Cinematic evidence:** separate city assembly, camera blocking and native picture validation. [Camera research and shot contract](research/CAMERA_BLOCKING_RESEARCH_2026-12-21.md).

**AI Creator:** compare scoped revisions and offline play separately from visual preference. [Verified Blender control](research/AI_CREATOR_CABINET_EDITABILITY_2026-12-21.md) · [five proposed cases](research/AI_CREATOR_BENCHMARK_PROTOCOL.md).

## 2026-12-21 research checkpoint

The [Unreal source study](research/UNREAL_59_ENGINE_LESSONS_2026-12-21.md) turns missing PSO warmup keys and lost unsaved deletions into independent regression checks. The [video review](research/UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md) adds an asset handoff contract and matched-camera checks. Prioritize the [v1 authoring-to-package fixture](BLACK_ENGINE_V1_RELEASE_GATES.md).


This guide connects the research archive to the decisions a Black Engine contributor has to make today. It describes the local review checkout, not a public release or a claim that the current state works on every platform. Keep dated findings unchanged; update the decision and link its evidence when a new run changes the answer.

| Problem | What we learned | What to do next |
|---|---|---|
| Reuse one sky across different renderers | Share authored data, not renderer assumptions. The baked atlas stays independent of compositing. | Follow the [shared sky playbook](../wiki/Shared-Sky-Playbook.md). Preserve the accepted preset and compare from the same camera and time. |
| Clouds need variation without looking like two systems | Six formations from a single cumulus model gave distinct silhouettes. A separate wisp layer was tried and rejected. The enlarged visible sun is intentional and is independent of the lighting sun. | Use yaw, wind, contrast and shape motion for scene-level tuning. Rebake lobe/erosion data for truly different silhouettes. Do not solve an art request by changing scene lighting or scene geometry. |
| A faster collision subroutine does not necessarily mean a faster tick | The sparse CCD index cut planner work and whole-tick time. In a sustained pile, it reduced checks but increased median time and did not finish more ticks. | Keep the opt-in default, test sparse and dense fixtures, and measure unfinished drift beside tail latency. See [physics field guide](../wiki/Physics-Experiments.md). |
| Pick a 3D solver for one next step, not for the entire engine | Jolt settled the tested pile earlier; Bullet had lower p99 tick time in that fixture. Neither result proves general superiority. | Keep Jolt for the walkable reference and Bullet as a cross-check. Do not promote the tiny CPU demo into a production 3D, GPU physics or lockstep claim. |
| An attractive screenshot can hide broken behavior | Scene captures, renderer timestamps, presented cadence and gameplay checks observe different things. | Follow the [validation ladder](../wiki/Validation-and-Benchmarks.md) and report exactly which layer ran. |

## Evidence from graphics research

- **Mesh and visibility:** Count unique source geometry, instance expansion and submitted triangles separately. A smaller visible set can still cost more if it breaks batches. Measure draw and command counts alongside timings; [Black-Mesh source trace](../wiki/Black-Mesh-Research-Trace.md).
- **Lighting:** Exact output and fewer candidate lights do not imply a frame-time win. The Station 04 tiled-lighting case kept the work reduction but did not show a robust timing gain; [engine case studies](../wiki/Black-Engine-Case-Studies.md). Keep direct lighting, indirect transport, and shadow-cache validity as separate questions.
- **Portability:** Record the actual adapter, selected backend, fallback state and presentation path. A shader build, CPU oracle or fallback cannot qualify a native renderer. A startup timeout is an unverified run, not a passed or failed comparison of pixels; [implementation evidence](../wiki/Implementation-Evidence-Guide.md).
- **Research candidates:** Sparse probes, radiance intervals and creative pipeline contracts belong in the [research atlas](../wiki/Repository-Research-Atlas.md) until they pass a relevant fixture. Do not use the project roadmap as a support table.

## Review checklist

1. Name one hypothesis, a fixed baseline, one change, and the observation that would disprove it.
2. Keep the fixture, camera or replay, inputs, defaults and qualification scope fixed. Where appropriate, include warm-up, sample count, p50, p99 and the exact boundary being timed.
3. Save both outputs and the invocation. For pixels, include a matched pair and classify any unexpected difference. For simulation, keep the first failing input and tick, and distinguish slow work from incorrect results.
4. State **verified**, **unverified**, or **proposal** for each path. Record negative results and why they constrain defaults.
5. Link the canonical guide from the wiki; keep detailed measurements in the original findings. Route remaining engineering work through [Next](NEXT.md), not a duplicate backlog here.

## Native interchange lessons and reusable qualification (2026-12-22)

The completed essential importer milestone demonstrates the research-to-implementation method: analytic oracle -> independent exporter/licensed input -> portable CPU -> native compute -> actual Scene PBR and shadow captures -> stable editable/cooked asset -> fresh independent package/CI. A source paper, CLI parse, screenshot or CI test alone does not establish full production readiness.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

Related evidence · [Native import test history](BLACK_ASSET_PIPELINE_ROADMAP.md#native-importer-evidence) · [Native importer milestone](BLACK_ASSET_PIPELINE_ROADMAP.md#essential-native-import-milestone-complete-2026-12-22) · [Scene interchange reports by batch](../wiki/Scene-Interchange-Production-Gates.md#evidence-by-batch)
