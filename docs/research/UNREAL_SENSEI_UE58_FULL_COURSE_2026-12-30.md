# Unreal Sensei — Unreal Engine 5.8 Beginner Tutorial 2026: Source-Constrained Full-Course Engineering Study for Black Engine

**Reviewed:** 2026-12-30. **Video:** [Unreal Engine 5 Beginner Tutorial 2026 — UE5 Starter Course](https://www.youtube.com/watch?v=e83pKSlfGR0) by Unreal Sensei. **Duration:** 5:50:19. **Engine version shown in creator description:** UE 5.8. **Video ID:** e83pKSlfGR0.

**Classification:** Research / design transfer / qualification proposal. **Not:** a full audio transcript, a frame-by-frame viewing, a code implementation, a performance certification, or proof of feature parity.

## Research integrity and source limitations

The official Unreal Sensei YouTube channel index exposes the course description, exact full-course duration, and all 31 chapter start times; that is the primary **video-derived** evidence used below. Direct YouTube video and transcript retrieval were unavailable: the YouTube API connector reported disabled/unavailable, web opening the video failed, and an unauthenticated yt-dlp metadata attempt hit a YouTube bot-authentication challenge. No browser cookies or authenticated access were obtained or used. Therefore the following 31-chapter ledger covers **all published chapters** and researches their underlying engineering topics, but it does not pretend to know each spoken explanation, on-screen setting, mouse action, exact UI sequence, or omitted caveat. The content is sourced from the chapter metadata, current Epic primary documentation, and the Black Engine repository's own files.

**Beware version confusion:** an older 2023 Unreal Sensei game video lasts 2:39:04, and an older 2022 course has similar chapters. Neither is this video. The actual 2026 5.8 course has distinct **AI MCP (3:43:42)** and **AI-generated C++ (4:07:50)** chapters. Chapter timestamps listed below were taken exclusively from the creator's 2026 description; older tutorial timestamps must not be substituted.

**Evidence tiers:** V = official video description/chapter (title/timestamp only); E = official Epic documentation of the technology; B = Black Engine repository documented capability; P = proposed design/benchmark. Per-chapter interpretations are E/P, not claims that a phrase was spoken.

**Video source:** https://www.youtube.com/channel/UCue7TFlrt9FxXarpsl872Dg (featured 2026 course + chapters).
**Local comparator baseline:** `docs/BLACK_ENGINE_EDITOR.md` and `docs/CURRENT_STATUS.md`, read from the THINKCOCO checkout on 2026-12-30; `wiki/Native-Level-Editor.md`, `wiki/Black-Mesh-Research-Trace.md`, `research/31-nanite-deep-research-2026-12-27.md`, and `docs/research/UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md` cover adjacent work. Existing 2026-12-21 review refers to different Unreal Sensei videos and is not evidence that this five-hour course has been watched.

## Executive decisions

1. **Highest leverage for Black Engine:** turn the existing native editor and portable project system into a trustworthy end-to-end project creation → asset import → environment authoring → runtime game → packaging loop.
2. **Do not rebuild proven foundations:** the repository already documents a Windows native editor with outliner, selection, transforms, undo/redo, preferences, project V5–V8, managed levels up to 32, portable asset browsing, async save staging, and precise tests. This is a source-build feature, not the December 25 binary release.
3. **BlackBridge is the natural AI adapter:** favor typed, bounded scene inspection/edit proposals, preflight diff, validation, undo and audit logs. The 5.8 Unreal MCP precedent matters more than copying a chatbot-like UI. Avoid unrestricted Python/C++ execution or automatic production deployment.
4. **Gameplay is a distinct product gate:** the UE Blueprint chapter is a useful prototype target but the current repository evidence does not establish an equivalent general-purpose Blueprint or safe visual scripting runtime.
5. **Appearance is measured, not copied:** Black Horizon dynamic GI and shadowing, Black-Mesh virtualized geometry, PBR materials, terrain, and instancing all deserve matched-camera comparisons against controlled references. A tutorial screenshot is not an algorithm benchmark.
6. **Create original assets:** the video and Fab discussion are workflow references, not permission to rehost Unreal Sensei course files, marketplace meshes or Epic-only licensed content in a public 0BSD repository.
7. **Separate current UE 5.9 documentation from the video:** official Epic docs accessed in December 2026 often show version 5.9; they are used as technological references and may describe later capabilities. Do not retroactively ascribe 5.9 behavior to the 5.8 demonstration.

## Course map: complete chapter metadata

Source: Unreal Sensei's official creator description of the linked 2026 video. Duration of final chapter ends at the published video duration, 5:50:19. The time windows give navigation, **not** verbatim commentary.

| Start / seek link | Creator chapter name | Approx. span | Transfer |
|---|---|---:|---|
| [0:00](https://youtu.be/e83pKSlfGR0?t=0) | Introduction | 2:05 | P1/P2 |
| [2:05](https://youtu.be/e83pKSlfGR0?t=125) | Create a Project | 3:01 | P1/P2 |
| [5:06](https://youtu.be/e83pKSlfGR0?t=306) | User Interface | 7:18 | P1/P2 |
| [12:24](https://youtu.be/e83pKSlfGR0?t=744) | Movement | 2:24 | P1/P2 |
| [14:48](https://youtu.be/e83pKSlfGR0?t=888) | Viewport Settings | 4:35 | P1/P2 |
| [19:23](https://youtu.be/e83pKSlfGR0?t=1163) | Moving and Creating Objects | 10:31 | P1/P2 |
| [29:54](https://youtu.be/e83pKSlfGR0?t=1794) | Post Process and Camera Exposure | 6:04 | P1/P2 |
| [35:58](https://youtu.be/e83pKSlfGR0?t=2158) | Lighting with Lumen | 14:38 | P1/P2 |
| [50:36](https://youtu.be/e83pKSlfGR0?t=3036) | Architectural visualization lighting example | 6:23 | P1/P2 |
| [56:59](https://youtu.be/e83pKSlfGR0?t=3419) | Introduction to Materials | 9:47 | P1/P2 |
| [1:06:46](https://youtu.be/e83pKSlfGR0?t=4006) | PBR Explained | 4:58 | P1/P2 |
| [1:11:44](https://youtu.be/e83pKSlfGR0?t=4304) | Textures | 15:55 | P1/P2 |
| [1:27:39](https://youtu.be/e83pKSlfGR0?t=5259) | Material Parameters and Instances | 5:31 | P1/P2 |
| [1:33:10](https://youtu.be/e83pKSlfGR0?t=5590) | Create a Master Material | 3:42 | P1/P2 |
| [1:36:52](https://youtu.be/e83pKSlfGR0?t=5812) | Import/Create a Static Mesh | 10:34 | P1/P2 |
| [1:47:26](https://youtu.be/e83pKSlfGR0?t=6446) | Move Assets Between Projects | 2:10 | P1/P2 |
| [1:49:36](https://youtu.be/e83pKSlfGR0?t=6576) | Sensei Master Material | 7:14 | P1/P2 |
| [1:56:50](https://youtu.be/e83pKSlfGR0?t=7010) | Landscape Sculpting | 11:26 | P1/P2 |
| [2:08:16](https://youtu.be/e83pKSlfGR0?t=7696) | Landscape Material | 13:29 | P1/P2 |
| [2:21:45](https://youtu.be/e83pKSlfGR0?t=8505) | Fab Unreal Marketplace | 16:33 | P1/P2 |
| [2:38:18](https://youtu.be/e83pKSlfGR0?t=9498) | Foliage Paint | 11:14 | P1/P2 |
| [2:49:32](https://youtu.be/e83pKSlfGR0?t=10172) | Nanite | 15:47 | P1/P2 |
| [3:05:19](https://youtu.be/e83pKSlfGR0?t=11119) | Create a Game with Blueprints | 38:23 | P0/P1 |
| [3:43:42](https://youtu.be/e83pKSlfGR0?t=13422) | AI: Connect AI to Unreal with MCP | 24:08 | P0/P1 |
| [4:07:50](https://youtu.be/e83pKSlfGR0?t=14870) | AI Generate C++ Code | 28:53 | P1/P2 |
| [4:36:43](https://youtu.be/e83pKSlfGR0?t=16603) | Castle Environment Build | 24:14 | P1/P2 |
| [5:00:57](https://youtu.be/e83pKSlfGR0?t=18057) | Modular Castle | 17:15 | P1/P2 |
| [5:18:12](https://youtu.be/e83pKSlfGR0?t=19092) | Medium Details | 15:05 | P1/P2 |
| [5:33:17](https://youtu.be/e83pKSlfGR0?t=19997) | Small Details | 12:00 | P1/P2 |
| [5:45:17](https://youtu.be/e83pKSlfGR0?t=20717) | Castle Game | 4:02 | P1/P2 |
| [5:49:19](https://youtu.be/e83pKSlfGR0?t=20959) | Outro | 1:00 | P1/P2 |

## Detailed chapter-by-chapter engineering ledger

### 01. [0:00–2:05 — Introduction](https://youtu.be/e83pKSlfGR0?t=0)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** The official outline opens the end-to-end creator course, not an isolated rendering paper.

**Black Engine transfer:** Keep the training exercise as a vertical slice: author, save, reopen, launch, play and package one scene.

**Concrete qualification:** Define a fixed sample project and a fully reproducible baseline; record engine revision and hardware.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 02. [2:05–5:06 — Create a Project](https://youtu.be/e83pKSlfGR0?t=125)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Project creation is the first onboarding and persistent-state contract.

**Black Engine transfer:** A New Project flow should create a manifest, default level, assets directory, renderer profile and recoverable editor state.

**Concrete qualification:** Create, close, reopen and run a blank project from a clean checkout; verify only expected files and stable IDs.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 03. [5:06–12:24 — User Interface](https://youtu.be/e83pKSlfGR0?t=306)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** The editor is simultaneously a visual tool, a content organizer and a command surface.

**Black Engine transfer:** Unify viewport, outliner, selection, details, asset browser, save and undo under one authoritative document model.

**Concrete qualification:** Perform object creation, selection, property edit, undo, save and reload without confusing focus or stale view state.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 04. [12:24–14:48 — Movement](https://youtu.be/e83pKSlfGR0?t=744)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Navigation is a learned interaction language distinct from gameplay input.

**Black Engine transfer:** Keep editor flycam, gizmo drag, viewport focus and game controls separately routable.

**Concrete qualification:** Test RMB+WASD/QE, pan/orbit/focus, high-DPI multi-monitor, cursor capture/release, and game/editor focus transitions.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 05. [14:48–19:23 — Viewport Settings](https://youtu.be/e83pKSlfGR0?t=888)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Visual feedback needs controllable view modes, camera speed and render-quality knobs.

**Black Engine transfer:** Use an editor overlay and versioned view settings rather than mutating scene-lighting truth to adjust previews.

**Concrete qualification:** Verify lit/unlit/wireframe modes, exposure, camera speed, output resolution and GPU cost under deterministic scenes.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 06. [19:23–29:54 — Moving and Creating Objects](https://youtu.be/e83pKSlfGR0?t=1163)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Placement is the core scene-authoring loop.

**Black Engine transfer:** Treat transforms and parenting as transactions with world/local coordinate modes, precision and undo.

**Concrete qualification:** Create, duplicate, group, rotate, scale, delete and undo objects; test nonuniform scales and parent-child transforms.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 07. [29:54–35:58 — Post Process and Camera Exposure](https://youtu.be/e83pKSlfGR0?t=1794)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Tone mapping/exposure can make material and GI defects seem fixed or broken.

**Black Engine transfer:** Store exposure, tone mapper, bloom and camera parameters separately; expose a neutral diagnostic look.

**Concrete qualification:** Compare HDR and display-referred images at fixed exposure; test auto-exposure range and camera cuts.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 08. [35:58–50:36 — Lighting with Lumen](https://youtu.be/e83pKSlfGR0?t=2158)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** The chapter introduces dynamic GI and reflections; its presence does not establish a precise algorithmic explanation.

**Black Engine transfer:** Compare Black Horizon's direct/indirect light, temporal response, reflections and shadow integration to Lumen behaviors, not marketing names.

**Concrete qualification:** Use two-room color bleed, moving emitter, mirror, thin wall leak, emissive cards, camera cut and dynamic object fixtures.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 09. [50:36–56:59 — Architectural visualization lighting example](https://youtu.be/e83pKSlfGR0?t=3036)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Archviz is a high-contrast quality test for contact shadow, interior bounce and realistic color management.

**Black Engine transfer:** Build one bounded interior test with fixed lighting and material calibration.

**Concrete qualification:** Compare day/interior/night variants, window illumination, emissives, shadow softness, exposure and reflective floors.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 10. [56:59–1:06:46 — Introduction to Materials](https://youtu.be/e83pKSlfGR0?t=3419)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** The material authoring UX matters as much as the runtime BRDF.

**Black Engine transfer:** Separate a reusable material definition from a concrete instance and its serialized overrides.

**Concrete qualification:** Inspect one material on spheres, planes and imported meshes under identical HDR lighting.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 11. [1:06:46–1:11:44 — PBR Explained](https://youtu.be/e83pKSlfGR0?t=4006)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Physical plausibility depends on color space, energy handling and consistent BRDF convention.

**Black Engine transfer:** Preserve metallic-roughness semantics, base-color sRGB decode, data-texture linear sampling and normal handedness.

**Concrete qualification:** Run metallic/roughness ramps, dielectric vs conductor, F0/IBL sanity and tangent-space normal seam tests.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 12. [1:11:44–1:27:39 — Textures](https://youtu.be/e83pKSlfGR0?t=4304)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Textures form a performance/memory pipeline as well as an artistic input.

**Black Engine transfer:** Add typed texture roles, color-space rules, mip generation, UV diagnostics, streaming and clear importer errors.

**Concrete qualification:** Test sRGB/linear mismatches, missing textures, alpha, normal polarity, UV seams, anisotropy and mip transitions.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 13. [1:27:39–1:33:10 — Material Parameters and Instances](https://youtu.be/e83pKSlfGR0?t=5259)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Parameter overrides reduce duplicate authoring and expensive recompilation.

**Black Engine transfer:** Version parent materials and typed instance overrides; permit per-instance scalar/color/texture changes without recompiling unchanged shader code.

**Concrete qualification:** Save/reload an instance, reimport its parent, verify override survival and stable GPU descriptor binding.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 14. [1:33:10–1:36:52 — Create a Master Material](https://youtu.be/e83pKSlfGR0?t=5590)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** A master-material workflow trades flexibility against shader permutations and UI complexity.

**Black Engine transfer:** Define a small standard PBR graph with controlled features and predictable shader variants.

**Concrete qualification:** Create stone, wood, glass proxy and metal variations; track compile time, shader counts, texture bindings and visual parity.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 15. [1:36:52–1:47:26 — Import/Create a Static Mesh](https://youtu.be/e83pKSlfGR0?t=5812)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** DCC-to-editor interchange must preserve more than positions.

**Black Engine transfer:** Reuse current glTF/FBX/OBJ and cooked asset pipelines; verify units, axes, pivots, normals, tangents, materials, UVs and collision proxies.

**Concrete qualification:** Cook a real Blender-authored mesh, edit it in the scene, reimport, undo and ship a source-free test package.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 16. [1:47:26–1:49:36 — Move Assets Between Projects](https://youtu.be/e83pKSlfGR0?t=6446)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Dependency closure is the central asset-migration problem.

**Black Engine transfer:** Treat a copied mesh as a graph of mesh, texture, material and animation dependencies; never silently lose referenced assets.

**Concrete qualification:** Migrate a multi-material asset with identical hashes; refuse missing/unsafe paths; guarantee original project unchanged.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 17. [1:49:36–1:56:50 — Sensei Master Material](https://youtu.be/e83pKSlfGR0?t=6576)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** The creator includes a named material workflow; its implementation and license are not inferred from the chapter name.

**Black Engine transfer:** Study the UX pattern rather than copying proprietary graphs or presets. Build an original typed library of common PBR controls.

**Concrete qualification:** Test a user-created master material on varied scene objects; benchmark permutations, texture counts and edit latency.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 18. [1:56:50–2:08:16 — Landscape Sculpting](https://youtu.be/e83pKSlfGR0?t=7010)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Heightfield sculpting needs a persistent editable data model with collision and tile boundaries.

**Black Engine transfer:** Start with heightfield additive/flatten/smooth brushes and transactional tile deltas rather than a full procedural world toolchain.

**Concrete qualification:** Build adjacent tiles in opposite edit orders; compare border heights, normal continuity, collision and undo/redraw.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 19. [2:08:16–2:21:45 — Landscape Material](https://youtu.be/e83pKSlfGR0?t=7696)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Terrain painting must distinguish spatial material weights from shader logic.

**Black Engine transfer:** Store stable layer IDs, weight maps, world-space UV scale, triplanar or slope variation and optional height blending.

**Concrete qualification:** Paint grass, soil, rock and snow across adjacent chunks; test normalization, seams, blend stability and memory.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 20. [2:21:45–2:38:18 — Fab Unreal Marketplace](https://youtu.be/e83pKSlfGR0?t=8505)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Third-party assets accelerate content creation but carry licenses, provenance and supply-chain risk.

**Black Engine transfer:** Integrate an audited external-file import pipeline, not Fab authentication or copying Epic-only marketplace assets into a 0BSD repo.

**Concrete qualification:** Import a permissively licensed original asset; record source, license, checksums, security scan, dependencies and reimport history.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 21. [2:38:18–2:49:32 — Foliage Paint](https://youtu.be/e83pKSlfGR0?t=9498)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** High vegetation density calls for instancing, deterministic distribution and paintable density masks.

**Black Engine transfer:** Separate foliage placement instances from source mesh copies; support density, radius, slope, random seed, variation and exclusion areas.

**Concrete qualification:** Paint a 100x100m fixture with repeated trees/grass; inspect instance count, draw calls, overdraw, HZB and save-reopen repeatability.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 22. [2:49:32–3:05:19 — Nanite](https://youtu.be/e83pKSlfGR0?t=10172)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** The chapter is about using Nanite in UE, not public proof of its full runtime internals.

**Black Engine transfer:** Carry over research 31/32 into Black-Mesh: hierarchy quality, error, GPU frontier, residency, conservative bounds and material path.

**Concrete qualification:** Show cluster/LOD overlays, cold/warm page faults, equivalent image error and frame timings; no Nanite-parity claims.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 23. [3:05:19–3:43:42 — Create a Game with Blueprints](https://youtu.be/e83pKSlfGR0?t=11119)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Gameplay scripting allows non-programmers to connect triggers, variables, rules and UI.

**Black Engine transfer:** Prototype a small validated event graph or typed scripting API only after a native gameplay runtime contract; do not clone all Blueprints.

**Concrete qualification:** One pickup->score->door->win sequence; deterministic events, errors, pause, persistence, packaging and no arbitrary filesystem access.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 24. [3:43:42–4:07:50 — AI: Connect AI to Unreal with MCP](https://youtu.be/e83pKSlfGR0?t=13422)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Creator explicitly allocates a separate chapter to AI editor control via MCP.

**Black Engine transfer:** BlackBridge should provide narrowly scoped read/plan/validate/commit editor actions with explicit project identity and audited permissions.

**Concrete qualification:** Agent reads scene, proposes one edit, produces diff, validates collision/asset provenance, commits once and proves undo.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 25. [4:07:50–4:36:43 — AI Generate C++ Code](https://youtu.be/e83pKSlfGR0?t=14870)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Generated gameplay code reduces authoring friction but can introduce build, security and correctness risk.

**Black Engine transfer:** Use sandboxed workspace branches, static checks, tiny testable generated components, review-before-merge and compiler diagnostics.

**Concrete qualification:** Prompt for a timer/interaction component; compile native Win/WSL paths, run tests, inspect diff and refuse out-of-scope writes.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 26. [4:36:43–5:00:57 — Castle Environment Build](https://youtu.be/e83pKSlfGR0?t=16603)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** This begins a scene-production sequence; the course's chapter label does not prove a specific construction method.

**Black Engine transfer:** Use references, measured graybox dimensions, camera targets and progressive detail budgets.

**Concrete qualification:** Produce a small castle-like original kit (not copying course assets) and a fixed camera traverse; accept graybox before art.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 27. [5:00:57–5:18:12 — Modular Castle](https://youtu.be/e83pKSlfGR0?t=18057)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Repeated architectural modules benefit from shared meshes, snap conventions and data-driven assembly.

**Black Engine transfer:** Specify sockets, grid increment, pivot rule, variant IDs and per-instance overrides; avoid thousands of duplicated meshes.

**Concrete qualification:** Create straight wall, corner, door, roof and tower modules; test snaps, scale, collisions and deterministic layout.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 28. [5:18:12–5:33:17 — Medium Details](https://youtu.be/e83pKSlfGR0?t=19092)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Medium-scale features carry shape language and gameplay navigability.

**Black Engine transfer:** Prioritize silhouettes, stairs, railings, doors, cover, walkability and lighting landmarks over small surface noise.

**Concrete qualification:** Evaluate fixed long/medium views, collision traversal and draw/triangle/texture budgets before microdetail.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 29. [5:33:17–5:45:17 — Small Details](https://youtu.be/e83pKSlfGR0?t=19997)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** Small details should be visual-budgeted and culled by projected size.

**Black Engine transfer:** Use decals, repeatable trim sheets, decals/normal maps and instancing where detail is subpixel.

**Concrete qualification:** Compare 1080p and 720p detail contribution, aliasing/shimmer, overdraw, density and p99 frametimes.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 30. [5:45:17–5:49:19 — Castle Game](https://youtu.be/e83pKSlfGR0?t=20717)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** The authored environment is converted into a playable loop, making a true end-to-end engine acceptance case.

**Black Engine transfer:** Use an actual packaged gameplay vertical slice as the primary exit criterion, not editor screenshots.

**Concrete qualification:** Start from package, spawn controller, navigate, interact with objects, complete objective, save/reload and exit cleanly.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.

### 31. [5:49:19–5:50:19 — Outro](https://youtu.be/e83pKSlfGR0?t=20959)

**Verified coverage:** This chapter title and start time occur in the creator's published video description; no verbatim transcript or verified frame-level demonstration is available in this audit. **Technical interpretation:** The official chapter list ends the course; it does not certify performance or shipping readiness.

**Black Engine transfer:** Record lessons, unresolved gates, source provenance and independent future work.

**Concrete qualification:** Archive a dated repeatable test manifest, images, GPU captures and a summary of remaining limitations.

**Risk/caveat:** Do not mistake a polished creator demonstration for an independent Black Engine benchmark. Record asset licenses, source revision, target hardware, inputs and expected output before implementing anything inspired by this chapter.


## Technical architecture findings beyond the outline

### A. Editor UX and project lifecycle (chapters 1–7)

A production editor is a transactional model of project content, not merely an image of a 3D viewport. The source system in `docs/BLACK_ENGINE_EDITOR.md` now documents selection outlines, 3D transforms, hierarchical outliner, multi-selection, material/environment adjustments, V5–V8 portable project data, up to 32 managed named levels, deduplication, recovery snapshots and background CPU save/open. This means the next work should target **completing the authoring-to-playable loop**, eliminating modal friction, demonstrating consistent input focus, and stable reimport/package behavior rather than recreating the first seven course chapters from scratch.

Potential pitfalls: view settings leaking into saved world state; WARP framebuffer tests assumed to prove physical GPUs; stale async work publishing over live edits; undo transactions spanning unrelated UI actions; ambiguity between editor and gameplay input; marker positioning and selection outlines that disagree with actual depth.

Recommended proof: cold app launch, new empty project, import 3 original objects, arrange 10 instances, light/camera edit, save, close, re-open, edit and undo, package, then launch the game on a second clean environment. Capture inputs, hashes, log and image differences; fail if it requires local untracked source assets.

### B. Lighting, exposure, GI and shadows (chapters 8–9)

Epic describes Lumen as dynamic indirect illumination and reflections: bounce, color bleeding, indirect shadow, emissive response, and reflections are separate visual phenomena with different representations and budgets. Black Horizon already has native light/shadow/GI building blocks. The right transfer is **quality validation and tool visibility**, not relabeling Black Horizon as Lumen. Compare fixed-exposure HDR image buffers, then tonemapped outputs. Demand separate direct-light, indirect-light, reflection, shadow and temporal-rejection diagnostics.

Suggested fixtures: two differently colored rooms with doorway; moving object occlusion; mirrored floor with offscreen source; emissive sign; thin walls; day-to-night transition. Track ghosting/leaks, shadow bias, geometry disocclusion, GPU stage time and cold first-frame behavior. Resolve contradictory lighting adjustments in the underlying color/exposure contract before tuning materials.

### C. Master materials, PBR and typed textures (chapters 10–17)

Material instances are an *authoring reuse mechanism*: a parameterized parent can be reused with typed overrides and shared compiled shader variants. They are distinct from an unbounded arbitrary node-graph compiler. Under an initial Black Engine scope, choose a small parameterized PBR family with explicit color-space, normal-map and alpha semantics. Record material graph/instance schema, canonical shader permutation key and source provenance.

Test baseColor/sRGB, metallic/roughness/data-linear, normal handedness, UV repeat, mip generation, A/B shader changes, color checker under fixed HDR env and material reimport. Build stable dependency closure when moving an asset between projects. Avoid promising that a FBX/GLB cook and an arbitrary Unreal project asset migration share a common archive format.

### D. Landscape, painting, marketplace assets and foliage (chapters 18–21)

Treat landscape height fields, paintable weight maps, collision/navmesh, runtime visible mesh and foliage instances as **separate but coordinated** representations. Power-of-two section sizing, border invariants, LOD, collision correctness and deterministic seeds are worth more than a sophisticated brush UI without reliable storage.

Rough architecture: height chunks and versioned layer maps; brush command journal; terrain material evaluator; slope/height rules with manual overrides; scatter records keyed to world-space chunks; GPU instanced batches and long-distance density reduction. A streamed geometry engine does not make masked leaf overdraw free. Add debug overlays for height delta, layer weights, foliage clusters, shadows and draw counts.

Fab should be referenced as an authoring marketplace with separate licensing. Black Engine must prefer its independent asset importers; a video tutorial involving Fab does not authorize redistribution of a purchased/UE-specific asset under the engine's 0BSD license.

### E. Nanite and Black-Mesh (chapter 22)

A tutorial introduction to Nanite is not the same as Epic's SIGGRAPH architecture. Black Engine already has dedicated deep research 01/11/20/31/32 and Black-Mesh components (cluster builder, hierarchy, error, frontier, GPU culling/HZB, page residency, native raster interface). Use this video mainly to identify what the **artist experience** should look like: import a high-detail object and adjust camera without hand-editing discrete LOD meshes.

The outstanding qualification is scene-scale end-to-end correctness and memory/performance under camera movement, not the number of source triangles alone. Test error threshold, parent fallback, page faults and asset/material parity independently. Do not claim production Nanite equivalence without uniform quality and matched hardware.

### F. Gameplay Blueprints, typed scripting and packaged play (chapters 23 and 29)

Epic Blueprints package object classes, components, construction and event graphs. Their pedagogical strength is a tight edit → play → inspect → revise loop. Black Engine's transferable design is a **minimal, deterministic event API** with source-visible logic, stable node IDs and type-checked inputs, rather than a full general-purpose graph UI before the game runtime is defined.

Suggested scoped vertical slice: player input triggers overlap with one pickup, score increments, a UI indicator changes, a door unlocks, a timer optionally runs, and reaching the exit shows win state. Use deterministic event ordering, finite-state transitions, safe serialization and controlled resource access. Verify a fresh package, not just editor Preview.

### G. AI/MCP, generated C++ and BlackBridge (chapters 24–25)

The video explicitly teaches AI editor connection via MCP and AI C++ generation. Official later Epic docs describe a local Unreal MCP server with tools for actors, Blueprints, material authoring, PCG, UI inspection and automation. Those docs are not proof that the video demonstrates all of those tools in UE 5.8. Also, a community 5.8 Python bridge example makes clear how dangerous an unrestricted Python editor tool can be.

BlackBridge opportunity: **read-only discovery → validated proposed changes → deterministic execution under explicit permissions → inverse/undo operation → proofs**.

Possible minimal tool contract:
- `editor.project_info()`: project ID/revision, engine/backend, schema and scene hash; no credentials.
- `editor.list_entities(scene_id, bounds, cursor)`: IDs, types, hierarchy, revisions and bounded pagination.
- `editor.get_entity(id)`: selected component data, finite transforms and dependency refs.
- `editor.plan_patch(expected_revision, operations)`: dry-run diff, invariant checks, limits, dependency scan.
- `editor.apply_approved_patch(plan_id)`: atomic scoped mutation, audit receipt and reversible transaction.
- `editor.undo(transaction_id)`: guarded exact undo, refusing intervening incompatible revisions.
- `editor.run_checks(target_id, suite)`: named bounded tests, no arbitrary command execution, complete receipts.
- `editor.capture_view(camera_id)`: current-source controlled visual evidence with hardware and hash metadata.

All names are **proposals**, not existing BlackBridge API claims. Include size limits, read/write distinction, timeout, idempotency key, per-project scope, human confirmation for destructive actions, arbitrary-path denial, and rollback on failure. Never accept a generated code patch because it compiles alone: perform diff review, safe local build, unit and integration test, gameplay replay and dependency/security checks.

### H. Original modular castle to playable environment (chapters 26–28 and 29)

A castle scene is a useful *reference workload* because it combines repeating modules, medium silhouette detail, small decorations, outdoor lighting, vegetation, navigation, collisions and actual gameplay. Do **not** copy the creator's exact castle model or downloadable assets into Black Engine's 0BSD source tree. Build an original tiny kit:

- Structural: wall, corner, door opening, roof, stairs, tower cap.
- Dressing: flags, lamps, stones, foliage, trim and surface decals.
- Gameplay: player start, collision, interactive door, collectible and win trigger.
- Graphics: one bright outdoor view, one interior, one night/emissive.
- Data: scene manifest, external source license manifest, dependencies, world camera and deterministic build seed.

Budget and validate each scale separately. Silhouette at long view > medium-scale gameplay landmarks > small decals and texture noise. A visually appealing still is not sufficient evidence of a stable packaged gameplay experience.

## Prioritized acceptance roadmap for Black Engine

| Rank | Proposed experiment | Reuse existing work | Concrete exit condition |
|---|---|---|---|
| P0 | Safe native editor authoring-to-package path | existing editor, V5–V8 project, asset/capture tests | cold project → save/reopen → clean playable package, with verified assets and no outside dependencies |
| P0 | BlackBridge bounded editor patch protocol | BlackBridge MCP, editor transactions and undo | wrong-project/write-out-of-scope refused; valid change dry-run and exact undo; audit receipt |
| P1 | Parameterized material instances and inspection | existing PBR/material import shaders and assets | three original material variants stay visually correct across save/reimport and backend |
| P1 | One original gameplay vertical slice | existing scene/animation/input/physics primitives as available | pickup → score → door → win in packaged native build |
| P1 | Small modular environment kit | native scene/asset registry | snap, collision, preserved asset IDs, fixed views and one-gameplay traverse |
| P1 | Lighting reference suite | Black Horizon shadows and GI | fixed-camera HDR differences/time/ghosting logs on day/night/interior |
| P2 | Heightfield brush/layer prototype | terrain and asset systems | deterministic multi-tile boundaries, undo/reload, collision and material painting |
| P2 | Foliage brush/instancing | GPU instancing/culling systems as verified | repeatable seeds, expected instance counts, low draw overhead and bounded memory |
| P2 | Black-Mesh artist diagnostics | Black-Mesh and research 31/32 | visible LOD/error/page telemetry and no holes along camera path |
| P3 | General node-graph authoring | only after typed gameplay domain proven | type checking, deterministic execution, serialization, undo and version migrations |
| P3 | Broad agent-generated C++ | only after safe patch/build gate | code review, static scans and supported-platform packaging gates |

No P0/P1 label means a feature is missing; check the current files and specific acceptance proof before planning work.

## Benchmark protocol and necessary negative tests

Every test should record: exact commit, GPU/driver, backend, display/internal resolution, CPU and RAM, input asset hashes/license, reference camera, deterministic seeds, capture ID, CPU/GPU timings p50/p95/p99, frame spikes, geometry counts, shader compile stalls, VRAM and image error. Keep cold and warm runs separate. In a gameplay test record complete event traces and state diffs.

Negative test fixtures: invalid units, nonfinite transformations, missing assets and textures, wrong normal map convention, conflicting project IDs, stale expected revision, undo after intervening edit, parent/child hierarchy cycles, out-of-bounds brush, terrain edge crack, duplicate foliage samples, malformed node ports, missing material parameter type, asset license conflict, unauthorized MCP write path, failed code build, invalid shell escape and clean package with unavailable source files.

**No blanket success on zero checks:** every validator should report intended objects, inspected count, skipped IDs and reason, with nonzero denominator when the test expects objects.

## External references / primary documentation

**Creator:**
- [2026 original video](https://www.youtube.com/watch?v=e83pKSlfGR0); [official creator channel and video description/chapter listing](https://www.youtube.com/channel/UCue7TFlrt9FxXarpsl872Dg).

**Epic documentation (live in December 2026; many pages display UE 5.9 instead of the video's 5.8):**
- [Blueprints overview](https://dev.epicgames.com/documentation/unreal-engine/overview-of-blueprints-visual-scripting-in-unreal-engine).
- [Anatomy of a Blueprint](https://dev.epicgames.com/documentation/unreal-engine/anatomy-of-a-blueprint-in-unreal-engine).
- [Unreal MCP](https://dev.epicgames.com/documentation/unreal-engine/unreal-mcp-in-unreal-editor).
- [Unreal editor scripting and automation](https://dev.epicgames.com/documentation/unreal-engine/scripting-and-automating-the-unreal-editor).
- [5.8 Unreal MCP + Python bridge community reference](https://dev.epicgames.com/community/learning/tutorials/l0R8y/unreal-engine-unreal-mcp-and-claude-code-in-ue-5-8-setup-and-a-python-bridge) — community, not core Epic shipping guarantee.
- [Lumen GI and reflections](https://dev.epicgames.com/documentation/unreal-engine/lumen-global-illumination-and-reflections-in-unreal-engine).
- [Lumen performance guide](https://dev.epicgames.com/documentation/unreal-engine/lumen-performance-guide-for-unreal-engine).
- [Nanite virtualized geometry](https://dev.epicgames.com/documentation/unreal-engine/nanite-virtualized-geometry-in-unreal-engine).
- [Material instances](https://dev.epicgames.com/documentation/unreal-engine/creating-and-using-material-instances-in-unreal-engine).
- [Landscape technical guide](https://dev.epicgames.com/documentation/unreal-engine/landscape-technical-guide-in-unreal-engine).
- [Landscape materials](https://dev.epicgames.com/documentation/unreal-engine/landscape-materials-in-unreal-engine).
- [Foliage Mode](https://dev.epicgames.com/documentation/unreal-engine/foliage-mode-in-unreal-engine).
- [Fab window](https://dev.epicgames.com/documentation/unreal-engine/fab-window-in-unreal-engine).
- [Fab license/download guidance](https://dev.epicgames.com/documentation/fab/purchasing-and-downloading-assets-in-fab).

**Black Engine first-party evidence and related research:**
- [Native level editor status](../BLACK_ENGINE_EDITOR.md).
- [Current implementation](../CURRENT_STATUS.md).
- [Previous different Unreal Sensei video research](UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md).
- [Existing AI Creator experiment](SENSEI_ENVIRONMENT_WORKFLOW_AUDIT_2026-12-23.md).
- [Black-Mesh detailed research](../../research/31-nanite-deep-research-2026-12-27.md).
- [Nanite original Deep Research](../../research/32-nanite-virtualized-geometry-original-research-2026-12-27.md).
- [Editor wiki](../../wiki/Native-Level-Editor.md).

## Outstanding evidence to upgrade this to genuine full-content coverage

Obtain the creator's authorized full transcript/captions or a directly reviewable recording; read all timestamped cues and inspect visual demonstrations/screenshots at critical chapters (e.g., 0:05, 0:36, 1:33, 2:49, 3:43, 4:08, 5:00, 5:45). Only then mark which instructions, UI details, explicit limitations, and author statements the video itself actually contains. Verify any exact hardware timings, performance/quality claims, asset rights and Unreal 5.8-specific toggles against the video's actual demonstration and release-pinned documentation. Preserve this document's V/E/B/P distinctions when updating.

**Publication note:** This is an independently authored analysis and implementation plan. Do not copy the full spoken transcript, paid course assets, or proprietary materials into the public repo. The source URL and chapter navigation links are sufficient to cite the original work.
