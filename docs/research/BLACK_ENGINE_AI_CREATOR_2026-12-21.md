# Black Engine AI Creator: multimodal 3D research and prompt playbook

**2026-12-21 · Research, proposed interfaces and evaluation plan. No AI provider is wired into Black Engine by this work.**

The goal is not an assistant that describes meshes. A creator should be able to give Black Engine a text brief, reference images, and an audio file, then get real editable meshes, texture sets, animation clips and scenes back. A person should be able to inspect and change the results without the AI or a network connection. Keep authoring in the editor/toolchain, not in the shipped runtime.

## Evidence and how to interpret it

The [papers manifest](ai-creator-papers.json) records the verified local downloads and exact source URLs.

- Epic's [Canvas overview](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-canvas-overview-in-unreal-engine) separates inputs, generated outputs and approved assets; its [MCP editor documentation](https://dev.epicgames.com/documentation/unreal-engine/unreal-mcp-in-unreal-editor) describes exposing existing editor operations. Borrow that separation, not the implementation. For the creator demonstrations and their limits, see the [two transcript reviews](UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md).
- [LL3M](https://threedle.github.io/ll3m/) demonstrates editable Blender assets made from code and refined against renders. [SceneCraft](https://proceedings.mlr.press/v235/hu24g.html) uses object relationships, numerical layout constraints and rendered feedback. Both support trying structured edits plus visual review. Neither proves which prompt/model is best for this engine or that generated meshes are ready to ship.
- [NVIDIA Kimodo](https://research.nvidia.com/labs/sil/projects/kimodo/) and its [constraint documentation](https://research.nvidia.com/labs/sil/projects/kimodo/docs/key_concepts/constraints.html) support conditioning motion on text plus pose, paths and contacts. Treat generation as an offline clip-drafting tool; retargeting and responsive gameplay locomotion need separate checks. Check licenses for any model, weights, dataset and outputs before integration or distribution.
- [Anthropic's engineering playbook](https://www.anthropic.com/research/building-effective-agents) describes starting with simple workflows and adding an evaluator or parallel workers only where useful. Its [agent evals notes](https://www.anthropic.com/research/demystifying-evals-for-ai-agents) inform scoring actual state changes rather than confident explanations.
- [Khronos glTF 2.0](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html) and its [asset auditor](https://www.khronos.org/blog/khronos-gltf-asset-auditor) give interchange and authoring checks. A valid GLB can still be outside Black Engine's supported subset or look wrong. Keep spec validation, engine import and visual acceptance as three separate checks.

## Architecture I would build

1. **Creator request and attachment desk.** Store a user-approved project, task brief, attachment references, modality, provenance, resource budget and stop condition. Scope the user-selected files to this request. Initially accept UTF-8 text, PNG/JPEG reference images and PCM WAV; expand only after format-specific tests. Image dimensions and crop coordinates come from the original; annotated coordinates stay in a documented top-left coordinate system. Audio markers use source-time seconds/ticks and preserve source offsets.
2. **Provider-neutral adapter.** Report actual capabilities per selected model: text, image, native audio, structured output, tool calling, file limits, supported combinations and local vs. remote. Verify with tiny fixtures. A vision-capable model may not accept audio, or may not accept attachments and tool calls in the same request; a job can split analysis from planning. Direct audio understanding is documented, for example, in [Google's audio guide](https://aistudio.google.com/docs/audio), but no provider is required here. Offer a labeled fallback: speech transcript for words and deterministic waveform/onset markers for sound timing, not a claim that the text model heard the audio. Preserve uncertainty and ask for review when an important cue is unclear. Never silently upload reference pictures, voices or private projects to another provider.
3. **Typed creator jobs, not unrestricted scripts.** First surface: inspect scene revision, create a bounded geometry/material recipe, dry-run an asset import or placement, request fixed-angle preview, propose an animation clip, validate, and apply an accepted patch through the editor transaction. The engine is authoritative about IDs, units, budget and permissions. Review revision/asset identities before commit; a stale plan has to rebase. Use schema-validated inputs and outputs, whether exposed to a local agent or through an [MCP tool surface](https://modelcontextprotocol.io/specification/2025-11-25/server/tools). Don't expose shell, arbitrary filesystem, unrestricted downloads, or spontaneous deployment as creator tools.
4. **Replaceable creative workers.** Text-and-vision planner interprets refs and selects tools. A controlled Blender adapter turns approved recipes into .blend and GLB; an optional model adapter can produce mesh/texture candidates; a motion adapter produces a clip, and a deterministic timer aligns accepted audio cues. Start with one planner and a repair pass; parallelize independent assets only when wall time improves. Keep editable sources, source references, review history, importer version and final outputs. Blender [supports background execution and disabling automatic scripts](https://docs.blender.org/manual/en/5.1/advanced/command_line/arguments.html); that flag is not an isolation boundary. Use an isolated, resource-bounded worker to compile fixed tool recipes, not arbitrary model-supplied Python executing inside Black Engine or on a privileged developer machine.
5. **Preview → validate → accept → package.** Workers write only to their own staging directories. Successful outputs are imported using the same tested path as hand-authored assets. Confirm colors, scale and seams in Black Engine from matched views, not just a Blender beauty pass. Keep the prior accepted asset if validation, cancellation or commit fails. Ship accepted mesh/material/animation/audio data only; no model downloads, tokens or endpoints required to play.

### Existing engine boundary

`engine/gltf_import.h` describes a useful but narrow static GLB ingress: one indexed triangle primitive, one optional PBR material, embedded PNG channels, no node transforms or multi-primitive material tables. This is not arbitrary glTF, skeletal animation or arbitrary model output support. For the first fixture, export one object per compliant GLB and apply placement through new scene tooling. Use the existing classic mesh and Project Horizon sky inspector as building blocks, not as evidence of a complete creator editor. The existing [procedural modeling research](../../research/25-procedural-modeling-ai-2026-12-01.md) already proposes a versioned recipe graph; the [creative systems study](../../research/30-creative-animation-and-generative-models-2026-12-01.md) covers timing and retargeting.

### Milestones and acceptance

| Milestone | What has to work |
| --- | --- |
| A. Image → real prop | Ruler-marked views + text produce a gray wood and brushed-steel prop. The source remains editable and a supported GLB imports. Check dimensions, pivot, triangles, UVs, colors and stable asset ID; approve before/after front, side and engine views. Run a mocked provider and one authorized real adapter before claiming model support. |
| B. Audio → editable timeline | A six-second synthetic WAV with known events produces timestamped cue markers. Prove native audio and transcript/onset fallback separately, with capability labels, timing tolerances and source-range clamping. Drive a rigid object or light first; no phoneme or emotion inference claim. |
| C. Character clip | A short constrained motion on one rig; verify root mode, retarget map, foot contacts, client-supplied fixed poses, curve continuity and clipping. Compare to an authored clip. Add a verified skeletal animation import/playback lane before advertising this feature. |
| D. Scene and game | Three independently generated/placed props plus the audio-driven motion: edit, undo, save/reopen, cook, run on a clean Windows profile. Then one playable game loop with input, success/failure, restart, offline package and a performance baseline. No mixed private game or engine release assets. |
| E. Broader creator support | Add provider adapters, image-to-material tools, more interchange formats, richer animation and optional graph UI based on tests. Local and remote generation paths qualify separately, with transfer, memory and time budgets. |

## Prompt recipes to start testing

Use six ingredients: **goal, grounded references, exact constraints, tool/output contract, what must stay unchanged, observable acceptance**. Follow with one requested change and exact evidence. Don't call a result finished because a model says it is. The example budgets are fixture targets, not claims about shipping limits.

### Prop and PBR texture set

> Build an editable abandoned-hotel writing desk from reference images A (front), B (side), and C (top). The supplied ruler fixes width at 1.20 m; use 0.60 m depth and 0.75 m height. Model a gray ash top, satin steel legs and one inset drawer, with its bottom centered at the origin on the floor. No brown or baked shadows. Keep one material group in this first import fixture and pack texture variation into the atlas. Stay under 6,000 triangles; use at most 1024 px maps. Produce the recipe/source, one supported GLB with embedded PNGs, a named PBR channel manifest, front/side/top renders, and a bounds, UV and validation report. Use sRGB for base color and linear data for normal and metallic-roughness; pack roughness in G and metallic in B. In revision 2, change only the drawer pull. List the changed node IDs and rerender the same cameras. Mark hidden geometry as assumed.

Judge real dimensions, supported material channels, silhouette error and seams under two lights. No missing PNGs, generated brand logos, material changes disguised as lighting, or silent fallback to proxy meshes.

### Animation with an audio reference

> On rig `prototype_humanoid-v1`, create a 3.0 s, 30 fps in-place clip: idle, reach with the right hand, stop on the door handle, then return to idle. The authored hand target is transform `door208.handle`; the touch cue is the supplied WAV marker at 1.20 s, to be verified against the source. Keep feet planted and root still; retain start and end key poses. Return a proposed clip and marker track, never overwrite the existing clip. Preview front and side with hand and foot trails. For this fixture target touch within one frame, hand within 2 cm at contact, less than 2 cm foot drift during planted spans, and no door penetration. Report how each was measured, and do not invent cue timing if the audio path is unavailable.

If using a first-generation rigid timeline, replace the character with a cabinet opening on the same cue. Label audio-only observations separately from trusted source markers.

### Scene

> Stage a gray-metal workshop shell from the floor plan and two authorized views. Use meters and the declared project origin. Deliver the asset IDs, positions, collision proxies and lighting setup as a scene patch. Place three approved props in separate owned files, then merge through the manifest, not by sharing writes. Keep the marked 0.90 m doorway and traversal corridor clear. Block out the layout first and import a runnable proxy scene before texturing. Deliver matched plan and walkthrough views under the same exposure. Don't change the camera, environment sky, door width, or neighboring scene. Fix overlap at asset ID `bench_01` only and provide a diff.

Judge clearances with engine colliders; use the reference renderer for appearance only. An image or photogrammetry-looking scene does not prove runtime topology, collision or asset rights.

### Small playable game

> Build a three-minute offline workshop loop using the established Black Engine controls and the neutral scene. Inspect desk → find reset note → activate three indicators in sequence → show a clear win state. Wrong order returns to a recoverable state. R restarts; exit and relaunch work from a clean folder. No account, combat or online features. Give a brief state-machine table, playable build, controls card and test report. Prove a normal win, wrong sequence recovery, restart after a win, missing asset failure, and fresh-package play. Keep existing input and saves for other demos untouched. Stop after the gates pass rather than expanding into a campaign.

## How to find “best” instead of guessing

Run the same four tasks above with **A: one-shot brief**, **B: structured brief with schema and references**, and **C: the same brief plus a validator/render/repair pass**. Freeze provider/model and tool versions, inputs, starting project and total call/time budgets; record seeds where supported, repeat across at least three examples per task, and randomize which output the visual reviewer sees first. Record first-pass and final validation, percent meeting hard constraints, visual preferences, manual rework minutes, budget, cancellation behavior and time-to-first-valid-result. A failed hard constraint cannot be rescued by a prettier frame. Run a parallel team only after a sequential baseline, and compare total resource consumption as well as elapsed time. No prompt, model or GPU performance winner has been measured in this pass.

## Native interchange lessons and reusable qualification (2026-12-22)

New verified engine contracts include source/part/rig identities, exact supported GLTF curves, real inspector bone/weight/clip edits, undo/reload, reference-safe immutable sources and offline native/runtime qualification. Apply them to authoring benchmarks as independent acceptance gates. Full AI text/image/audio provider, model creation, general scene and game-generation workflows remain proposals, not implemented services.

[Engineering retrospective](../BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

### Sensei environment workflow: implementation research (2026-12-23)

[Source audit and Black Engine transfer plan](SENSEI_ENVIRONMENT_WORKFLOW_AUDIT_2026-12-23.md) records the pinned workflow, reference/camera/object-mask comparisons, scoped transactions, geometry and material gates, bounded review loops, editable kit contracts and future benchmark acceptance criteria. These are research targets, not shipped features; scene-interchange qualification remains independent. No external generation was run.
