# Unreal Sensei UE5.8 Starter Course (2026) — Black Engine Engineering Transfer

**Source:** [Unreal Sensei: Unreal Engine 5 Beginner Tutorial 2026](https://www.youtube.com/watch?v=e83pKSlfGR0) (5:50:19), chapter metadata from the creator's official YouTube channel. **Research date:** 2026-12-30.

**Read the [full engineering report and all 31 chapter notes](../docs/research/UNREAL_SENSEI_UE58_FULL_COURSE_2026-12-30.md).**

## Evidence boundary

This is a researched chapter-by-chapter guide using the actual 2026 UE5.8 course description and primary Epic documentation. Direct transcript/video retrieval was blocked, so it is **not** a frame-by-frame viewing or a quotation of everything said. Do not conflate this 5h50 course with older 2023 or 2022 Unreal Sensei tutorials.

## Which parts transfer to Black Engine?

| Course range | Black Engine opportunity | What proves the transfer |
|---|---|---|
| 0:00–35:58 | Project creation, viewport, object manipulation, camera and exposure | One portable project, save/reopen/undo and stable hardware capture |
| 35:58–56:59 | Black Horizon dynamic GI, architectural lighting | HDR and fixed-exposure A/B on moving-light/interior scenes |
| 56:59–1:56:50 | Typed PBR, texture roles, reusable material instances, asset migration | Material/asset dependency closure, reimport and cooked package |
| 1:56:50–2:49:32 | Terrain heightfield sculpt, painted material layers, instance foliage | Tiles, undo, collision, vegetation counts and rendering cost |
| 2:49:32–3:05:19 | Black-Mesh virtualized geometry artist experience | LOD and page debug views, valid resident frontier and performance |
| 3:05:19–3:43:42 | Game creation with a small Blueprint-like typed event system | Pickup/score/door/win loop in a clean native packaged game |
| 3:43:42–4:36:43 | BlackBridge scoped MCP and safe AI-generated C++ | Read/plan/diff/commit/undo, build/tests, deny out-of-scope writes |
| 4:36:43–5:49:19 | Original modular environment and detail budgeting | Modular kit, consistent sockets, fixed views, playable traverse |
| 5:49:19–5:50:19 | Wrap-up and evidence handoff | Dated metrics, limitations and clean build |

## Recommended order

**First:** complete native editor-to-runtime loop and safe MCP patching. The existing editor already has substantial tested authoring, multi-scene, portable project and recovery functionality; do not start from zero.

**Second:** create reusable PBR material variants and one tiny gameplay test, then assemble an original castle-like kit as a repeatable content benchmark.

**Third:** layer in terrain sculpt/paint, foliage instancing and Black-Mesh instrumentation, each behind separate acceptance tests.

**Later:** general graph scripting and broad agent-generated C++, only after deterministic runtime semantics, safe permissions, build gates and independent tests.

## Do not copy without checking

- A chapter named Nanite does not prove all Nanite internals; use the [Nanite guide](Nanite-and-Virtualized-Geometry.md) and [Research 31](../research/31-nanite-deep-research-2026-12-27.md).
- Material or marketplace convenience is not permission to relicense third-party meshes as 0BSD.
- Current UE 5.9 official docs may describe features added after the tutorial's UE 5.8.
- AI-assisted editor access must use explicit project scope, bounded typed tools, validation and undo, not an unrestricted filesystem/terminal bridge.
- A beautiful creator video is not a GPU benchmark or clean packaged game qualification.

## Adjacent Black Engine documents

[Native level editor](Native-Level-Editor.md) · [Terrain and procedural worlds](Terrain-and-Procedural-Worlds.md) · [Materials and Lighting](Materials-and-Lighting.md) · [Sensei environment workflow](Sensei-Environment-Workflow.md) · [Unreal 5.9 research playbook](Unreal-59-Research-Playbook.md)

**Source rights:** link to the original video and use original reproduction fixtures; do not rehost its full transcript or course assets.

## Chapter index check

The [chapter report](../docs/research/UNREAL_SENSEI_UE58_FULL_COURSE_2026-12-30.md) contains 31 consecutive intervals. The first starts at zero and the last ends at 21,019 seconds (5:50:19). Each URL offset matches its printed start time. This verifies the index internally. The underlying video and transcript were unavailable for independent review.
