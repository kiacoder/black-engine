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
