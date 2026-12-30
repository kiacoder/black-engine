# Camera blocking and native capture

**Authoring and QA:** use the [capture evidence guide](Scene-Handoff-and-Capture-Evidence.md) for what to check on props, sampled motion and encoded media.

Full subtitle passes: [city assembly (533 cues)](../docs/research/UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md#full-caption-pass-opening-to-sign-off) and [camera blocking (482 cues)](../docs/research/CAMERA_BLOCKING_RESEARCH_2026-12-21.md#full-caption-pass-opening-to-sign-off). Captions are evidence about the creators' accounts, not Black Engine benchmarks or claims about visual playback.

## Start with a shot, not a render

Block the camera in a simple 3D scene, keep a fixed source clock, and preserve the editable route. Near props tell the viewer scale; mid-distance action motivates the camera movement; the distant reveal needs time to register. Plan motion and effects on separate tracks. Use an intentional cut only when the shot brief calls for it.

[Timestamped camera study and shot contract](../docs/research/CAMERA_BLOCKING_RESEARCH_2026-12-21.md) · [AI city assembly review](../docs/research/UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md) · [AI Creator research](AI-Creator-Research.md)

## Blender to the engine

1. Freeze units, origin, camera settings, event markers and matching review viewpoints.
2. Keep the editable Blender file and export named camera poses. Qualify transform conversion, view orientation and framing before adding new render features.
3. Review a short low-resolution Black Engine sequence. Inspect the first, last and critical frames; validate continuous motion and any intended holds, cuts or loops.
4. Save the input paths, screenshots, selected output evidence and current limitations together. A generator-produced movie cannot qualify a native camera path or gameplay.

This is a research playbook. It does not claim a shipped cinematics editor, arbitrary animated lens import, 4K qualification, or tool parity with the source demos.

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Shot acceptance

Keep a reference frame with a foreground landmark, a distant landmark and the intended subject. At each cut, compare framing and occlusion before comparing color. A matching output frame count can still conceal a one-frame shift. The [export timing example](Cinematic-Time-and-Reproducible-Export.md) gives a timing check independent of camera placement.
