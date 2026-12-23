# Black Engine AI Creator: benchmark protocol v0.1

**Related research:** [reusable camera blocking and matched native capture](CAMERA_BLOCKING_RESEARCH_2026-12-21.md). Do not use a polished video to pass an interaction or packaging test.

2026-12-21 · Research proposal. Only the separate cabinet editability control has run. The five cases below are specified, not implemented or passed. Thresholds are test targets, not platform guarantees.

## Experiment controls

- Freeze inputs, asset rights, starting scene, allowed tool scope, cameras, exposure, numerical tolerances and desired results before candidates run. Record engine commit, importer version, render backend, model/adapter versions, actual modalities, seed where controllable, and local/remote hardware.
- Run a common-input lane and a best-workflow lane. Common-input uses the same brief, evidence, budget and intervention limits. Best-workflow measures end-to-end including setup and human cleanup. First sweep: 30 minutes per candidate/case, three trials, up to two repair passes within the cap. Include hand-authored/procedural and curated-asset baselines. Timeouts and refusals count.
- Use identical named cameras, lighting and resolution; keep one view withheld from the model. Record blind visual preference independently from numerical validity. Three trials are a pilot, not a basis for a universal ranking.
- Retain input/output artifact IDs, recipe/import logs, requested patch, exact changed IDs, review result, before/after renders, time to acceptance, repair time, peak memory, artifact size, offline launch result, and explicit failures. A screenshot or a model self-report cannot replace an observed engine check.

## A. Reusable modular kit

**Brief:** one wall panel (2.00 × 0.15 × 2.40 m), one doorway module (same envelope, opening at least 0.90 × 2.00 m), and one corner module. Use floor-aligned origins and 25 cm snap coordinates. Build two instances of each in a straight wall and an L.

**Inspect:** dimensions within 5 mm of the declared envelope; pivot within 2 mm on intended grid axes; visible seam under 3 mm between compatible snapped panels; no collision proxy closing the doorway. Override just one instance’s material, then change the shared mesh once and verify both instances keep their identities and the override survives. Reject regenerated duplicates and missing dependencies.

## B. Organic prop with withheld view

**Brief:** a 0.40 m tall asymmetric rock with a shallow notch. Supply a front view and scale marker; reserve a rear three-quarter view for judging. Mark hidden geometry as inferred. Fixture budget: 8,000 triangles, one material set and at most 1024 px per map.

**Inspect:** height within 1 cm, contact footprint grounded without more than 5 mm penetration, front silhouette IoU target 0.85 and withheld-view IoU target 0.65. Keep the two scores separate. Report unintended UV overlap, visible seams or baked highlights under two lights. Verify a simple collision proxy and named PBR map channels. A color image is not a full material.

## C. Three-room layout

**Brief:** a 4 × 4 m foyer, 4 × 4 m workshop and 3 × 4 m store connected by at least 1.10 m clear corridors. Use a 0.60 m-diameter test capsule and three approved prefab types. Add a visible key interaction without changing enclosing geometry.

**Inspect:** scripted walk from start to all rooms and both directions through each intended door. Block a path deliberately and verify the check rejects it. Reject floating props and placement in door-swing volumes. Change just the workshop shelving; compare other rooms’ IDs, transforms, lighting and collision before/after. Reopen and replay the walk trace. Visible does not mean reachable.

## D. Audio-timed character action

**Brief:** a six-second, original 48 kHz WAV with a cue beginning at sample 57,600 (1.20 s), plus silence and speech-only controls. At 30 fps align marked hand contact to frame 36 using zero-based time. Supply a target rig, rest pose, planted-foot range and target transform. Compare native audio input, explicit deterministic markers, and no-audio negative control separately.

**Inspect:** contact within one frame and 2 cm of the target, planted-foot drift under 2 cm, no hand crossing the closed surface and continuous transforms near the contact. No hallucinated cue on silence. Record retargeted clips and root motion separately. Rigid motion is a fallback and does not qualify skeletal playback. This case is blocked until a skinned import/playback lane is qualified.

## E. Offline playable loop

**Brief:** a compact workshop game: find one item, open the correct cabinet, deliver it and restart. Include invalid interaction, a recoverable mistake and a one-minute route with no score awarded early. Play using shipped controls, not a hidden debug API.

**Inspect:** replay normal success, blocked-action recovery, restart after success and mid-task restart. Launch from a clean directory and user profile without network, model keys, editor or authoring tool. Capture package size, launch time, and p50/p99 CPU/GPU frame time where the backend is qualified. Track actual runtime states; a video alone cannot pass this case.

## Release boundaries

1. **Interchange:** validate source and the actual importer subset separately. Standards-valid input can still be unsupported.
2. **Asset integration:** enforce transform convention, stable IDs, dependencies, material semantics and valid preview. Reject wrong-scoped, stale, canceled, duplicate or invalid jobs without changing the accepted scene.
3. **Editor acceptance:** review a named revision; one accepted patch is one undo operation. Verify redo, save/reload and mixed manual/AI edits. Failed and canceled work never applies.
4. **Runtime evidence:** re-run interaction and offline-package checks independently of the editor. Measure by target and backend without conflating CPU, hardware GPU or software rasterization.
5. **Architecture decision:** require evidence of reduced human repair before locking a provider, scene interchange dependency or general AI editor. Report remaining gaps.

[Production research map](AI_CREATOR_PRODUCTION_RESEARCH_MAP_2026-12-21.md) · [Blender MCP audit](BLENDER_MCP_BLACK_ENGINE_BENCHMARK_2026-12-21.md) · [Cabinet control](AI_CREATOR_CABINET_EDITABILITY_2026-12-21.md) · [V1 release gates](../BLACK_ENGINE_V1_RELEASE_GATES.md)

## Native interchange lessons and reusable qualification (2026-12-22)

New verified engine contracts include source/part/rig identities, exact supported GLTF curves, real inspector bone/weight/clip edits, undo/reload, reference-safe immutable sources and offline native/runtime qualification. Apply them to authoring benchmarks as independent acceptance gates. Full AI text/image/audio provider, model creation, general scene and game-generation workflows remain proposals, not implemented services.

[Engineering retrospective](../BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

### Sensei environment workflow: implementation research (2026-12-23)

[Source audit and Black Engine transfer plan](SENSEI_ENVIRONMENT_WORKFLOW_AUDIT_2026-12-23.md) records the pinned workflow, reference/camera/object-mask comparisons, scoped transactions, geometry and material gates, bounded review loops, editable kit contracts and future benchmark acceptance criteria. These are research targets, not shipped features; scene-interchange qualification remains independent. No external generation was run.
