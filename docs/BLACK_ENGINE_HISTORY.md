# Black Engine: the development history

## 30 December 2026: Black Echo late-room and Scene integration

The portable reference mixer gained a bounded four-delay room reverb network, smooth per-voice send and global room controls, actual Scene entity acoustic bindings and deterministic authored room presets. 45,537 synthetic checks passed strict GCC/sanitizers; native and portable Windows 3/3 and real 48,000-frame endpoint completion passed. [Audio evidence and limits](BLACK_ECHO_AUDIO_ROADMAP.md).

## 30 December 2026: native terrain and directional-shadow investigation

Main [0ba84ef](https://github.com/kiacoder/black-engine/commit/0ba84efc1640e263faa9cba2c14a4504ad73ddea) published three terrain/foliage regression modes (6/6 hosted workflows). The subsequent 29/31 native candidate left 407 D3D12 curved false-shadow pixel/cases; the fine-derivative attempt was rejected. Same-primitive clip-depth reconstruction and bounded curvature/subpixel handling resolved the strict residuals. Main [02bc48e](https://github.com/kiacoder/black-engine/commit/02bc48ed8bfcc0b99e207e1935d7f744e74ee4cf) passed 43/43 native tests, all 16 curved scenarios with preserved contact shadows, final v47 five-camera replay and 10/10 hosted workflows plus the dynamic check. [Final evidence](GPU_SHADOW_QUALIFICATION_2026-12-30.md) / [Historical candidate](GPU_QUALIFICATION_HANDOFF_2026-12-30.md). #8 is a scoped investigation, not an additional confirmed bug fix.

## 27–29 December 2026: native level editing and project files

The native Windows editor grew from the visible flat dialog into a compact level workspace with independently editable Project Horizon objects, volumetric transform tools, a hierarchical outliner, searchable content, preferences, undo/redo and viewport controls. The original 151 authored entities were refined into 3,420 authored entities, or 3,492 including the existing player rig, without modifying original GLB sources. Portable storage evolved from self-contained V1 to named V5, managed V6, shared V7 and explicit V8 semantic fragments, then lazy activation, incremental encoding, background manual and automatic recovery saves and background project opening. The full local native and WARP regression is documented with test counts, exact framebuffer comparisons and scope. No production readiness or end-to-end FPS is claimed. [Editor engineering log](BLACK_ENGINE_EDITOR.md) · [public benchmark results](PUBLIC_BENCHMARKS.md) · [public issue register](PUBLIC_ISSUES.md).

On December 28, renderer optimization PR [#5](https://github.com/kiacoder/black-engine/pull/5) and scoped security repair PR [#6](https://github.com/kiacoder/black-engine/pull/6) entered remote main. Their CI evidence and remaining dependency limitations are distinct from the local editor qualification. The existing public Project Horizon release remains the December 25 package.

## 24–25 December 2026: audit remediation and consolidation

The project consolidated seven worktrees into one active main, integrated earlier 2D and compatibility work, qualified browser/runtime, native RHI, test, repository and application fixes, published Project Horizon as the current preview replacing Alpine, and added a minimal visible Windows Scene Editor. At [f8fb86a](https://github.com/kiacoder/black-engine/commit/f8fb86afa3c197a488843c3e8e46faa9ade8b6d8), 406 commits were reachable; 100/179 scoped reports verified and 79 carried over. Actual NVDA, active high contrast and focused Windows native rendering tests are dated evidence. [Complete retrospective, mistakes, lessons and 58-commit first-parent repair timeline](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md). The pre-existing 22 December history below remains a dated snapshot.

**Historical snapshot: 22 December 2026, 14:43 Tehran (UTC+03:30).** Source checkpoint [`b567acb`](https://github.com/kiacoder/black-engine/commit/b567acb12bee3a9f402e4a1d333dbc8cbb3ca37a), before this history document. Project directed by Kiacoder; work includes human direction, AI-assisted development, research, implementation, testing and documentation.

## When did Black Engine begin?

There are three distinct birthdays: the project, working software, and the hosted repository. They should never be conflated.

| Milestone | Verified timestamp / date | Evidence |
| --- | --- | --- |
| Earliest local project record; formal founding / constitution | **2026-11-07 13:07:11 +03:30** | [Root commit 2880733](https://github.com/kiacoder/black-engine/commit/28807339927e13f647f5f5cbfadc0d775e778f20) creates README and master plan; README explicitly says engine skeleton not started |
| Functioning local prototype, at the latest | **2026-11-10** | [Archived November 10 handoff](archive/handoffs/HANDOFF-2026-11-10.md): Windows D3D12 two-cube demo already ran, 5/5 CPU tests; explicitly no commit yet |
| First tracked engine implementation | **2026-11-13 16:12:48 +03:30** | [Foundation commit 7ae80af](https://github.com/kiacoder/black-engine/commit/7ae80af22486b6bebe627457023d21b3ac50a435) imports actual C++ source, CMake and tests, including earlier handoff |
| GitHub repository created (originally private) | **2026-11-17 17:48:04 UTC / 21:18:04 +03:30** | [GitHub REST repository metadata](https://api.github.com/repos/kiacoder/black-engine), repository ID 1461768530; [private checkpoint record f35b89a](https://github.com/kiacoder/black-engine/commit/f35b89a0d60b740b2b35d2d3cfef76ae645c53a7) |
| First recorded GitHub prerelease | **2026-12-01 19:58:17 UTC** | [Renderer Foundations v4 developer checkpoint](https://github.com/kiacoder/black-engine/commit/e76aefc); prerelease metadata, not proof it was public that day |
| Public preview and open-source launch records | **2026-12-08** | [Public preview commit](https://github.com/kiacoder/black-engine/commit/953a7b3440226eb6a0db157a30117307b76ab2a0), [license commit](https://github.com/kiacoder/black-engine/commit/ed5d88f), [Alpine Pass v2 prerelease](https://github.com/kiacoder/black-engine/tree/a144ae6e7593384c29bec54a9c5a4bc8260cbeac) |

At the snapshot, the project was **45 elapsed days and about 1 hour 36 minutes old**, and the hosted GitHub repository was **34 elapsed days and about 17 hours 25 minutes old** (35 calendar days between Nov 17 and Dec 22). The first tracked code was roughly 39 days old. The public-preview record was 14 calendar days old. An earlier undocumented idea or coding session may have existed, but its exact time is not proven. The local November 10 snapshot establishes working software before the November 13 code commit, not the precise first moment of coding.

## Phase 1 — founding and research (November 7–8)

- **Nov 7:** Constitution ratified. Black-Mesh virtualized geometry, Black-Horizon lighting/GI, Black-Upscale temporal reconstruction, low-end hardware targets, original-system research and evidence-first contracts were the original direction. Research sweeps studied geometry virtualization, dynamic GI, memory, upscaling, physics/destruction, animation, materials/transparency, lighting, reflections, terrain, shadows, audio and VFX. Gap-map ranking and dead-end ledgers explicitly separated hypotheses from implemented features. Research is recorded in [the research index](../research/README.md) and [the historical gap map](archive/snapshots/GAP_MAP.md).
- **Nov 8:** The research expanded to Lumen internals, DDGI/RTXGI, occlusion lineage, GigaVoxels and the SIGGRAPH Advances archive, with corrections to mistaken interpretations rather than repeating them. No engine implementation commit exists yet.
- **Nov 9–12:** No commits on the snapshot's reachable history. The Nov 10 handoff records real local work in this interval: C++23, Win32/D3D12, depth, camera, raw input, BlackMath, immutable CPU mesh ownership, validated scene handles and five passing CPU tests. The live scene-update change still required visual acceptance at that point. This is a key example of development happening between commits.

## Phase 2 — first renderer and RHI (November 13–14)

- **Nov 13:** First engine implementation commit. The user accepted live scene manipulation and input, the renderer adopted fence-tagged deferred GPU retirement, and six CPU suites passed. Then the renderer was extracted from the app into a reusable PIMPL, diagnostics were added, and the Black Cube logo selected. [Foundation](archive/snapshots/FOUNDATION.md) and [Nov 13 handoff](archive/handoffs/HANDOFF-2026-11-13.md).
- The Render Hardware Interface contract froze a common API ([RHI v1](https://github.com/kiacoder/black-engine/commit/daf5141)); D3D12, Vulkan and OpenGL were migrated, followed by WebGL (first-party WASM) and WebGPU with browser pixel-readback evidence. Browser results refer to the bounded historical demos, not equivalent support for the present full renderer. See [RHI contract](RHI_CONTRACT.md) and [backend record](archive/ledgers/BACKEND_OPEN_TASKS-legacy-through-2026-11-16.md).
- **Nov 14:** D3D11 fallback, D3D9 Minimal and WebGL1 Minimal tiers were recorded. Scene-scale benchmarks and VSync plumbing separated measurement from demo limits. A D3D12 upload strategy initially measured slower; device-local placement won at tested sizes, while Vulkan staging hit a barrier failure. SoA scene, auto-instancing, persistent rings, faster boot and a BSX-loading foundation were recorded. [Nov 14 handoff](archive/handoffs/HANDOFF-2026-11-14.md). These are historical measured checkpoints, not current full API parity promises.

## Phase 3 — Black-Mesh (November 15–21)

- **Nov 15:** GPU hierarchy and RHI campaign checkpoint; waves 3–10 tested staged geometry, RHI dispatch and CPU LOD. Detailed historical records are in the [27 archived handoffs](archive/INDEX.md), including [wave 10](archive/handoffs/HANDOFF-2026-11-15-wave10-rhi.md) and [CPU LOD](archive/handoffs/HANDOFF-2026-11-15-black-mesh-lod1.md).
- **Nov 16:** Recursive LOD, geometric error, parent representations, spatial/connected clusters, neighbor graph, lossless leaf frontier, continuous renderer-owned LOD, count-buffer indexed indirect draws, GPU visibility compaction and dispatch dimensions, persistent GPU LOD atlas. Tested/detailed evidence is in [Black-Mesh findings](../research/BLACK_MESH_FINDINGS.md), [recursive LOD handoff](archive/handoffs/HANDOFF-2026-11-16-black-mesh-recursive-lod.md), [16 Nov archive](archive/INDEX.md) and [GPU atlas commit](https://github.com/kiacoder/black-engine/commit/b3f12d7). Historical experiments did not establish general Nanite equivalence.
- **Nov 17:** Production geometry and GPU LOD checkpoint; private GitHub repository created and local history published privately. The original implementation checkpoint [41ec302](https://github.com/kiacoder/black-engine/commit/41ec302) is preserved. The hosted repository is not the start of the project.
- **Nov 18–20:** No reachable commit dates. Do not infer inactivity during this interval.
- **Nov 21:** [Black-Mesh v1 and Horizon One graphics foundation](https://github.com/kiacoder/black-engine/commit/5703dda) captured virtual geometry, asset streaming, visibility and D3D12/Vulkan bindings. Commit reports **57/57 enabled Debug tests and 57/57 Release tests**; this is a historical suite, not a current full test count.

## Phase 4 — atmosphere, Project Horizon and renderer foundations (November 23–December 1)

- **Nov 23:** [Black Horizon H3.4 atmosphere foundations](https://github.com/kiacoder/black-engine/commit/d85b696). The engine shifted toward physically motivated atmosphere/material/lighting experiments and increasingly representative scenes.
- **Nov 24–29:** Git has no commit in this span, but the dated **Nov 29** reconciliation records extensive local Project Horizon evidence: detailed terrain, trees, grass, rocks, world visibility and shadow-page experiments, physically derived diffuse illumination, HDR environment approximations, cached atmosphere LUT versus direct reference, clustered lights, native raster comparisons, materials, glass, environmental props, offline spatial authoring and route/collision-oracle work. Versions v0.13–v0.49 are scene/demonstration checkpoints, not engine production releases. Exact measurements, failures and limitations are in [Project Horizon findings](PROJECT_HORIZON_FINDINGS.md) and [current status](CURRENT_STATUS.md). Dynamic collision, whole-scene performance, glass parity, full runtime GI and tooling remained incomplete.
- **Dec 1:** Research expanded into radiance transport, 2D and creative technology; [renderer foundations v4 checkpoint](https://github.com/kiacoder/black-engine/commit/e76aefc) preserved accumulated development. [GitHub prerelease](https://github.com/kiacoder/black-engine/commit/e76aefc) was recorded at 19:58:17 UTC. It was labeled prerelease; the earlier repository was private, and publication timestamp alone does not establish visibility.

## Phase 5 — visual quality, audits and public preview (December 2–8)

Black Visual Guardian (BVG) became an evidence harness for controlled render comparisons, with explicit pass/fail gates rather than subjective quality claims. Many milestones were documented in source/status notes before the next Git checkpoint.

| Date | Dated technical records |
| --- | --- |
| Dec 2 | Renderer foundations V5.1–V6.2; visual repair V1–V4 (glass, environment and GI); BVG V1–V4 lighting forensics; renderer repair V1–V11. |
| Dec 3 | BVG repair V12–V27: successive lighting, reflection, geometry and timing investigations, with failures retained. |
| Dec 4 | V28–V36: further controlled native comparison and optimization work. |
| Dec 5 | V37–V52: baseline/evidence refinement, deferred and reflection investigations, repeatability, cache and timing qualification. V46 remained an accepted experimental baseline, not a production default. |
| Dec 6 | V53–V56: diagnostic A/B comparisons, chart/triangle/volume GI witness replay, independent lighting residual audits, shadow texel checks and timing failure analysis. |
| Dec 7–8 | V57/V58: scene/manifest compatibility and cache-rebinding comparisons. Current-scene V58 achieved 60/68 original and 61/71 expanded guardian gates; best archived 61/68 and 62/71. Some lighting gates and stable timing qualification remained open. |

See the dated [BVG status entries](CURRENT_STATUS.md) and [current evidence](BVG_CURRENT_EVIDENCE.md) for precise measurements and rejected defaults. A later source checkpoint captured accumulated work; a report date is not a commit date.

**Dec 8:** Public preview documentation, community and accessibility guidance, [0BSD license for original software](LICENSING.md), public research wiki, tutorials, primary-source evidence atlas, executable graphics labs and renderer invariant tests entered the history. Alpine Pass provided a self-contained Windows D3D12 preview. The initial prerelease published at 09:56:16 UTC; corrected [v2](https://github.com/kiacoder/black-engine/tree/a144ae6e7593384c29bec54a9c5a4bc8260cbeac) published at 10:03:13 UTC after a foreground lighting fix. Both are explicitly prereleases. The original constitution's proposed MIT/zero-third-party policy is historical, not the current license or dependency inventory: the current original software is 0BSD, and isolated references and later importer dependencies have separately documented terms.

## Phase 6 — renderer checkpoint, platform expansion and teamwork (December 15–16)

- **Dec 9–14:** No reachable Git commits in this interval. That does not prove a pause in development; no unsupported exact dates are assigned here.
- **Dec 15:** [Renderer foundations v6.2/BVG checkpoint](https://github.com/kiacoder/black-engine/commit/50e89e0), public preview history merged, portable Vulkan SDK discovery and Linux CPU CI added. The previous visual-quality reports and renderer code moved into the tracked history without reclassifying their experimental results as production validation.
- **Dec 16, morning:** Native Linux roadmap defined in 64 gated tasks, strict GCC/Clang fixes, cross-platform environment/clock and window contracts, platform probe, Vulkan loader ownership, actual Vulkan instance/device enumeration, standalone X11 and Wayland surface probes. Universal platform/RHI/WSI/XR/console expansion was planned, not implemented in full. [Linux roadmap](BLACK_ENGINE_LINUX_ROADMAP.md), [universal roadmap](BLACK_ENGINE_UNIVERSAL_ROADMAP.md).
- **Dec 16, afternoon:** Parallel team work expanded native Wayland shell lifecycle, device/queue/swapchain prerequisites, bounded present, 1x1 readback and validation-layer evidence. Mesa Lavapipe software ICD was pinned in CI; Windows regression gate ran alongside Linux. RHI audits rejected unsupported backend requests instead of silently falling through to D3D12. This proves bounded platform probes, not a qualified physical Linux GPU renderer.
- **Dec 16, 2D/gameplay:** Native engine 2D transforms, camera, sprites, render queue, geometry, atlases, animation, scene hierarchy, fixed ticks, input, CPU rasterization, textures, tile maps and collision queries. The headless game became a Win32 reference frontend with input-trace playback, exact replay, ghost trials, personal-best persistence, original Ghost Circuit art and reusable UI. The day ended with fixed-step 2D physics and grounded crate stacks. [2D physics](2d/physics2d.md), [2D source checkpoint](https://github.com/kiacoder/black-engine/commit/883a7d9), [Ghost Circuit](https://github.com/kiacoder/black-engine/commit/62bf734).
- **158 distinct Dec 16 commits** are recorded in the complete ledger, including parallel branch work, documentation and fixes. The count is not 158 independent new features.

## Phase 7 — physics and the playable graphics reference (December 17–20)

- **Dec 17:** Persistent rotating 2D contacts, conservative rotating-box sweeps, moving-body continuous collision detection (CCD), bounded remaining-tick event processing and initial contact resolution. These remained opt-in experimental paths in areas where stability/performance was not yet proven.
- **Dec 18:** Ordered/axis-aware broad phase, pair pruning, sustained dense workload gates, cap telemetry, deferred impacts and near-grazing bounds. Dense crush scenarios exposed limits even when candidate counts improved; subsequent fixes focused on approaching/timed corner contacts. [2D physics evidence](2d/physics2d.md) and [physics experiments wiki](../wiki/Physics-Experiments.md).
- **Dec 19:** Rotating CCD release/re-entry and initial overlap tests progressed. [3D Crate Lab](3d/crate_lab.md) introduced a pinned Jolt reference, then synchronized Jolt/Bullet comparisons and a walkable first-person sample. This is a reference lab, not a claim that the engine's first-party general 3D solver or GPU physics is complete. A canonical shader source was shared with RHI consumers. A tracked-tree measurement found **241,572 nonblank source lines** including tests/tools, excluding generated artifacts and unrelated games; [240K milestone](BLACK_ENGINE_240K_MILESTONE.md).
- **Dec 20:** User-approved one-family cumulus sky migrated into Project Horizon's engine integration. Vulkan captures at 0/60 seconds and CPU settings tests passed; the D3D12 timed startup was unverified. README and native captures updated; engine-only history merged to main without including separate game development. At measured snapshot `f69dedf`, the full tracked text repository was **1,137,621 physical lines**, including **786,134 generated shader-header lines**, **249,863 nonblank source lines** and **27,006 Markdown lines** (distinct counting definitions; do not sum them as mutually exclusive totals). [Repository size methodology](REPOSITORY_SIZE.md), [cumulus evidence](PROJECT_HORIZON_CUMULUS_SKY.md), [gallery](PROJECT_HORIZON_GALLERY.md).

## Phase 8 — AI authoring, Linux integration and asset interoperability (December 21–22)

- **Dec 21:** Headless sky settings inspector with validated parameter changes and undo/redo (not visible editor UI). Research expanded from Unreal 5.9 source review, benchmark/release gates, Blender MCP and multimodal AI authoring to scene handoff, camera blocking and reproducible asset evaluation. The cabinet-handle experiment proved a narrow Blender editability check, not an engine AI creator. [Research evidence](research/UNREAL_59_ENGINE_LESSONS_2026-12-21.md), [AI creator benchmark](research/AI_CREATOR_BENCHMARK_PROTOCOL.md).
- **Dec 21:** Native Linux feature history integrated through [PR #1](https://github.com/kiacoder/black-engine/pull/1) into main at [a8097c4](https://github.com/kiacoder/black-engine/commit/a8097c4). Verified GCC/Clang CPU and software-rendered X11/Wayland Vulkan smoke tests; full native rendering parity, physical GPU and Steam Deck still open.
- **Dec 22:** [Universal asset pipeline](BLACK_ASSET_PIPELINE_ROADMAP.md) defined **98 selected format entries** (not 98 completed formats). The essential interchange group GLB/glTF/FBX/OBJ/MTL was split into qualified increments:

| Batch | Commit | Verified capability and scope |
| --- | --- | --- |
| 1 | [121789f](https://github.com/kiacoder/black-engine/commit/121789f), [afcb2c1](https://github.com/kiacoder/black-engine/commit/afcb2c1) | Foundational native CPU static importer and strict checks, GLB/glTF, vendored FBX parser and OBJ/MTL; recursive JSON type portability fix. |
| 2 | [cc1f9cb](https://github.com/kiacoder/black-engine/commit/cc1f9cb) | Static scene parts, multi-material tables, concave OBJ and standalone MTL, multiple glTF buffers and texture support. Hosted Windows/GCC/Clang passed. |
| 3 | [ecff532](https://github.com/kiacoder/black-engine/commit/ecff532) | Sparse/vertex color accessors, normals and object/group partitions, FBX tangent/material fidelity and node motion, shared pinned JPEG decoder. Local tests passed; hosted Clang rejected three FBX initializer warnings. |
| 4 | [b567acb](https://github.com/kiacoder/black-engine/commit/b567acb12bee3a9f402e4a1d333dbc8cbb3ca37a) | Native GLB/glTF translation/rotation/scale, LINEAR/STEP/CUBICSPLINE clip evaluation, actual Blender fixtures, transactional failures; FBX Clang warnings fixed. Local Windows and GCC 14/14 targeted tests; two native CPU checks; hosted [Windows](https://github.com/kiacoder/black-engine/actions/runs/51039352202) and [Linux GCC/Clang](https://github.com/kiacoder/black-engine/actions/runs/51039352157) all passed. |

Follow [Batch 1](BLACK_ASSET_INTERCHANGE_BATCH_01.md), [Batch 2](BLACK_ASSET_INTERCHANGE_BATCH_02.md), [Batch 3](BLACK_ASSET_INTERCHANGE_BATCH_03.md), [Batch 4](BLACK_ASSET_INTERCHANGE_BATCH_04.md) for the actual test records and limitations. These are native CPU pathways, not full skeletal deformation, editable rigs, all material extension semantics, cook/reimport, GPU or visual parity.

## Recorded GitHub prereleases

The three historical release records below retain their original publication timestamps; their release pages and remote tags were retired by December 25, 2026. Historical row links now target preserved source checkpoints, not live downloads.

| Tag | Published UTC | Classification |
| --- | --- | --- |
| [renderer-foundations-v4-dev-20261201](https://github.com/kiacoder/black-engine/commit/e76aefc) | 2026-12-01 19:58:17 | Historical prerelease (retired) |
| [alpine-pass-dev-20261208](https://github.com/kiacoder/black-engine/tree/400b1ac753161bd6d036f64f900f92af991744d0) | 2026-12-08 09:56:16 | Historical prerelease (retired) |
| [alpine-pass-dev2-20261208](https://github.com/kiacoder/black-engine/tree/a144ae6e7593384c29bec54a9c5a4bc8260cbeac) | 2026-12-08 10:03:13 | Historical corrected prerelease (retired) |
| [project-horizon-mountain-base-dev-20261225](https://github.com/kiacoder/black-engine/releases/tag/project-horizon-mountain-base-dev-20261225) | 2026-12-25 16:05:16 | Current Windows mountain-base development prerelease |

Source: historical GitHub release metadata recorded in the original snapshot; [current GitHub releases metadata](https://api.github.com/repos/kiacoder/black-engine/releases) now lists the Project Horizon prerelease. Historical timestamps are retained rather than reinterpreted from the current API. No v1 production release is claimed.

## Full records and how to read them

- [Complete 288-commit ledger](BLACK_ENGINE_COMMIT_LEDGER_2026-12-22.md): every distinct commit reachable from the snapshot, grouped by the original author date in Tehran, with a direct SHA link and per-day counts. Merge history is included; charting commits does not measure effort.
- [Historical archive](archive/INDEX.md): 27 dated session handoffs plus foundational snapshots and the historical backend ledger. Historical claims may have been superseded.
- [Current status](CURRENT_STATUS.md), [research index](../research/README.md), [master roadmap](BLACK_ENGINE_MASTER_ROADMAP.md), [release gates](BLACK_ENGINE_V1_RELEASE_GATES.md) and [platform guide](PLATFORM_BUILD.md): distinguish implemented, tested, experimental and planned capabilities now.
- Separate game projects and temporary local experiments are not included in the repository commit/line counts. Project Horizon is an engine-facing demo/reference, not a completed commercial game or editor.
- This is a sourced reconstruction up through Dec 22, not a claim that every hour or uncommitted task is observable. Historical notes provide the best evidence for work that was not committed on the day it occurred. Add future milestones with dated primary evidence, and regenerate the commit ledger against an exact snapshot rather than silently changing the historical count.

## What comes next (not completed at this snapshot)

Skeletal animation/skin deformation and morph targets; robust editable scene identity and asset cook/reimport; visual/material parity and GPU paths; full tested Linux/native graphics parity; editor and AI creation integration; general physics qualification; production packaging. The project is still an ambitious development preview, regardless of repository size.

## Subsequent milestone (after historical commit-ledger snapshot)

- Dec 22, Batch 5: [native GLB/glTF skeletal CPU skinning](BLACK_ASSET_INTERCHANGE_BATCH_05.md), independent Blender sleeve geometry comparison and native Scene updates. This does not change the pinned 288-commit historical ledger; FBX skeletal, GPU and editor playback remain open.
- Dec 22, Batch 6: [FBX rigs, D3D12/Vulkan GPU compute skinning and native live preview](BLACK_ASSET_INTERCHANGE_BATCH_06.md). CPU/GPU parity, original eleven-joint walker and native readbacks verified. Diagnostic synchronous GPU skinning, not production GPU-only animation.

- Dec 22, Batch 7: [resident GPU animation, locomotion graph, root translation, morph and crowd tests](BLACK_ASSET_INTERCHANGE_BATCH_07.md). Native D3D12/Vulkan preview; portable CPU qualification. Historical ledger remains pinned.

- Dec 22, Batch 8: [Native Scene PBR animation and interchange fidelity](BLACK_ASSET_INTERCHANGE_BATCH_08.md): 8 influences, textured FBX rig/morph, KHR_mesh_quantization subset, OBJ normal-map rendering. Historical ledger remains pinned.

## Batch 9 asset runtime qualification (2026-12-22)

Native cooked .bchar static/animated assets, BSX v3 eight-influence storage, native Win32 character inspector, per-actor GPU residency lifecycle and licensed interchange corpus now have scoped acceptance evidence. The 11-asset offline Windows package passed 46/46 entry checks on RTX 4060 Vulkan/Direct3D 12 CPU/GPU paths; the identical cooked assets passed Linux CPU playback. Full format conformance, arbitrary source curves, full rig/mesh authoring, advanced animated render modes, clean-machine packaging and physical Linux graphics remain open. BAP-F001/F002/F003 are not marked fully complete. See [Batch 9 evidence](BLACK_ASSET_INTERCHANGE_BATCH_09.md).

## Batch 10: asset production qualification (2026-12-22)

Cooked .bchar v2 preserves supported native glTF curves exactly (v1 reader compatibility); FBX adds authored event/STEP boundary sampling and mixed rigid/skinned geometry. Core UV1 and shared OBJ/MTL material UV transforms expanded; native inspector now supports additive existing-bone TRS keys, numeric normalized vertex weights, clip transitions and persistent undo/redo. Static CRT, independent Fox GLB, dense 32-actor Scene PBR tests and source-independent offline archive verification were added. Windows and Linux CPU/headless suites are green; full specification coverage, rig/topology/paint-brush authoring, diverse clean retail GUI and physical Linux GPU remain unqualified. See [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md).

## Essential native import milestone: COMPLETE (2026-12-22)

Owner marked the five essential extensions complete for their **verified native importer/runtime profile** after Batch 10. BAP-F001, F002 and F003 are closed at this milestone (three grouped roadmap entries, five unique file extensions); not a certification of every vendor extension or production-ready engine as a whole.

| Extension | Native scope | Milestone |
| --- | --- | --- |
| `.glb` | Binary glTF static meshes, materials, rig/morph animation and native curves | Complete |
| `.gltf` | JSON glTF and supported dependencies, same declared native rig/material profile | Complete |
| `.fbx` | Supported native binary/ASCII rigid and skeletal assets, textures, morphs, event-aware cooked animation | Complete |
| `.obj` | Native polygon mesh, UV/normal/tangent and material partitions | Complete |
| `.mtl` | Native supported material definitions, image maps, shared planar UV transforms | Complete |

Evidence: [Batch 10](BLACK_ASSET_INTERCHANGE_BATCH_10.md), 58/58 fresh-package checks, 18/18 native tests, 33/33 CPU on each OS, 13 cooked assets, [Windows CI](https://github.com/kiacoder/black-engine/actions/runs/51086097327) and [Linux CI](https://github.com/kiacoder/black-engine/actions/runs/51086097533) both green on `65197e3`. Windows native Vulkan/D3D12 ordinary PBR CPU/GPU; Linux portable CPU/headless. Full-format conformance, unsupported advanced material/FBX/OBJ semantics, clean retail GUI and physical Linux GPU remain separately tracked. BAP-F095 and F098 are broader material coverage tasks and stay open; the supported MTL/glTF material importer itself is included in this completed milestone.

## Native interchange lessons and reusable qualification (2026-12-22)

Dec 22 follow-on timeline: 121789f Batch 1; afcb2c1 compiler correction; cc1f9cb Batch 2; ecff532 Batch 3; b567acb Batch 4; dfff719 Batch 5; 7e00f40 and c50bc96 Batch 6; 9e1db16 Batch 7; 21f23de Batch 8; d0cf7ed Batch 9; 65197e3 Batch 10 with both CI green; 1e74ccd owner milestone close. These dated commits are subsequent additions to the older historical ledger, not a recalculation of its historical count.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Scene interchange geometry cache Batch 1 (2026-12-22)

BAP-F004 OpenUSD (.usd/.usda/.usdc/.usdz) has a working explicit pinned SDK bridge, F005 Blender (.blend) a trusted-local pinned Blender GLB-to-native cook bridge, and F006 Alembic (.abc) a working optional native C++ Ogawa SDK importer including changing topology. Shared .bgcache exact authored sample/previous-sample hold runtime, source-free Windows and Linux CPU packages; actual native Windows Vulkan and D3D12 ordinary PBR captures. Windows 18/18 fresh-package entry checks and Linux 5/5 passed locally. Full-format, Linux host Blender, native Linux graphical and production isolation/large streaming gates remain open; the three roadmap rows stay unchecked. [Technical evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_01.md).

## Scene interchange Batch 2 (2026-12-22)

Batch 2 verified confined USD layer composition and multi-member layer-only USDZ; packed PBR and multi-object/mixed rigid+skin Blender conversion; native Alembic concave planar polygon/animated face-set partitions and one-open sequential cooking; explicit topology-compatible cache interpolation. Windows and WSL 36/36 selected engine regressions each, Windows 26/26 and Linux CPU 7/7 fresh-package checks; native Windows Vulkan/D3D12 proofs. All three format production rows remain open: rich source semantics, Linux authoring/graphics, isolation, large streaming and final CI gates. [Batch 2 detailed evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_02.md). [Production acceptance matrix](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## Scene interchange Batch 3 (2026-12-22)

Batch 3 verifies bounded USD PreviewSurface PBR textures and layer+image USDZ bundles, eager local payloads with authored offset clocks, independent public and actual Blender-exported sources, and native material oracle. Windows/WSL 36/36 engine regressions each; Windows 39/39 and Linux CPU 10/10 fresh-package checks; USD versus independent glTF native rendered images differ only one RGB intensity in 11/614400 pixels. BAP-F004 remains open for broader semantics, editor, SDK/native route and security; .blend/Alembic rows remain open. [Batch 3 report](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_03.md). [Production acceptance matrix](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## Scene interchange Batch 4 (2026-12-22)

Batch 4 qualifies the exact Blender 5.2.2 host on both Windows and WSL Linux, explicitly opted-in seekable Zstd source containers, bounded evaluated Mirror/Array/Triangulate geometry and independently animated rig palettes. It retains source-free native playback and exact Blender/engine validation. BAP-F005 remains open for broader semantics, version matrix, dependency isolation and editor/reimport qualification. [Detailed Batch 4 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_04.md).

## Blender 5.3 stable qualification (2026-12-22)

Blender 5.3.0 stable (build 02f0899d78e3) and existing pinned 5.2.2 LTS now have verified Windows and WSL source-to-cooked mesh/rig/PBR/modifier profiles. Explicit backward support: 5.2.45 source on 5.3.0. 5.3.31 source on 5.2.2 refuses; no silent downgrade. All eight real 5.3 sources yield byte-identical native assets across OS. Other versions, pointcloud/Gaussian splats, arbitrary modifiers, NLA, shapes and hostile-file processing remain open. [Release and test evidence](BLACK_ASSET_SCENE_INTERCHANGE_BLENDER_53.md).

## Scene interchange Batch 5 (2026-12-22)

Batch 5 verifies native Alembic animated inherited visibility and independent property clocks, explicit v2 mixed empty/visible frames, bounded disk-range streaming with single encoded-frame cache, actual Blender 5.3 issued-archive numeric oracle, and source-free Windows Vulkan/D3D12 and WSL CPU. In a 64 MiB archive peak process memory fell about 89.6% Windows/82.4% Linux with identical eager playback. Fresh package 73/73 Windows and 23/23 Linux CPU. Blender hidden-frame export timing discrepancy is documented, not silently corrected. All three production rows remain open. [Detailed Batch 5 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_05.md).

## Scene interchange Batch 6 (2026-12-22)

Batch 6 adds bounded worker launch/cancellation, strict Linux isolation for self-contained USD and native Alembic, explicitly refused unsupported strict routes, upgraded Pillow 13.0.0, libjpeg-turbo 3.2.2 and Alembic 1.8.13, malformed-file and exact cooked replay verification. Blender 5.2.2/5.3.0 remains verified in trusted authoring mode; actual strict Blender background startup is not qualified. The Windows worker is not an OS filesystem/network sandbox. All three production rows stay open for security/platform, semantic coverage, reimport and final release gates. [Batch 6 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_06.md).

## Scene interchange Batch 7 (2026-12-23)

Batch 7 adds the editor-facing scene asset registry with stable UUID, content-addressed cooked revisions, source/dependency/tool provenance, stale detection, bounded transactional reimport and rollback, cooperative cancellation and revision-bound character overlay namespaces. Twelve unit checks and seven real workflow scenarios per Windows/WSL passed, including strict-positive WSL USDZ/Alembic and intentional Windows strict refusals. Native Vulkan editor handoff restored all three original images bit-for-bit after source removal. All three format production rows remain open for full final qualification, broader semantics, host security, complete GUI and physical Linux graphics. [Batch 7 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_07.md).

## Scene interchange Batch 8 (2026-12-23)

Batch 8 final planned qualification verifies an independently authored Blender DCC workload (36 parts, 33,152 triangles) through all six source extensions, three repeat cooks per OS, exact cross-platform asset hashes, exact 36 per-authored-path USD mesh/material payloads, strict WSL closed USDZ/native ABC, and 19-asset fresh packages (86/86 Windows, 28/28 WSL Linux CPU). Six public USD cases include four intentional unsupported refusals; two genuine upstream Alembic HDF5 archives refuse. Bounded trusted workflows are qualified, but all three production rows remain open because broader semantics, full host isolation, GUI, p99/physical Linux GPU and exact-revision hosted gates remain. Do not equate finishing planned batches with full production ready. [Batch 8 qualification](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_08.md).

## Scene interchange Batch 9 (2026-12-23)

Batch 9 adds explicit USD Skel classicLinear animation baking through pinned 26.11 SDK into native source-free geometry caches. Genuine RiggedSimple (50 authored poses) and RiggedFigure (2 authored, 31 resampled poses) pass independent position/normal oracles on Windows and WSL including strict Linux with exact cooked hashes; two-root local composition, source-free registry rollback and actual native Vulkan/D3D12 render verified. Default unsupported rig refusal remains. This is a baked animation lane, not native editable USD joints or arbitrary UsdSkel. Full production rows stay open. [Batch 9 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_09.md).

## Scene interchange Batch 10 (2026-12-23)

Batch 10 implements a separate explicit OpenUSD native editable classicLinear rig route through the pinned SDK into GLB joint hierarchy/TRS/4-8 influence skinning and native .bchar. Genuine public rigs, Z-up centimeters, eight influences and independent palettes pass native deformation oracles on Windows and WSL bounded/strict; actual Vulkan/D3D12 GPU skinning and Win32 bone/weight editing, save/reopen, registry reimport/rollback pass. Native blended-affine normal policy intentionally differs from SDK-weighted normals and is documented; physical Linux GPU, broad source semantics, strict Windows and full editor/release qualification remain open. Blender/Alembic scope is unchanged; BAP-F004/F005/F006 remain unchecked. [Batch 10 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_10.md).

## Scene interchange Batch 11 (2026-12-23)

Batch 11 closes the bounded editable USD source-normal convention gap with weighted individual joint inverse transposes in C++ CPU, Vulkan/D3D12 compute and resident PBR, serialized in backward-compatible .bchar v3; ordinary assets still write v2. Native dense/sparse UsdSkel blend shapes and animated weights are retained, independently checked against the actual USD SDK across six cases and 214 time evaluations per Windows/WSL route. 36/36 selected CPU regressions each OS; 12 native render runs and both Win32 inspector paths pass. Full source semantics, strict Windows, physical Linux graphics and release gates remain open; Blender/Alembic scope unchanged. BAP-F004/F005/F006 remain unchecked. [Batch 11 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_11.md).

## Scene interchange Batch 12 (2026-12-23)

Batch 12 qualifies mapped USD mesh-local palettes, reordered sparse animation joints with rest fallback, corrective inbetween native morph tracks, and actual USD binary16 scale interpolation in .bchar v4 (v1-v3 readers remain compatible). Real 20-joint/19-mesh-joint/4-animated-joint and six-morph test; 239 time evaluations per Windows/WSL route, 36/36 selected CPU regressions each OS and 12 real native render runs plus both Win32 inspector proofs. Source logical shape editing, broader USD/Blender/Alembic semantics and platform/security/release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 12 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_12.md).

## Scene interchange Batch 13 (2026-12-23)

Batch 13 qualifies native OpenUSD morph-only assets without a synthetic source skeleton, and mixed skeletal, morph and rigid animation in one cooked scene. Canonical independently sampled translation, orientation and scale tracks retain parent-child hierarchy; dense, sparse and corrective in-between morphs use the native runtime. Three independent routes evaluated 435 source/runtime sample times, Windows and WSL CPU suites passed 36/36 each, and 18 physical Windows GPU/CPU render runs plus four actual inspector edit/reset/undo proofs passed. All F004-F006 production gates remain open; no full specification or physical Linux GPU claim. [Batch 13 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_13.md).

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Scene interchange Batch 14 (2026-12-23)

Batch 14 preserves original named USD logical morph drivers and nonzero primary/in-between knots in GLB metadata and backward-readable .bchar v5. Native Win32 inspector edits one logical scalar, resolves the correct signed adjacent knot coefficients, leaves other drivers unchanged, and verifies exact edit/clear/Undo pixel restoration on Vulkan and Direct3D 12. Three Windows/WSL routes passed 63 independent edit comparisons (maximum error 4.68428e-7), 435 original animation samples and registry checks; four native GPU editor runs passed. Older v2/v4 assets reopened; ordinary glTF/FBX direct morph edits unchanged. This supersedes the logical-overlay gap in Batch 13; cross-node/partition synchronization, source curve reauthoring, mapped baked/native parity, broader format semantics, strict Windows, physical Linux hardware GPU and clean release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 14 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_14.md).

## Scene interchange Batch 15 (2026-12-23)

Batch 15 extends the explicit baked USD route to reordered sparse joint mappings, dense/sparse morph targets, signed corrective inbetweens, morph-only and mixed animated scenes. Shared SDK shape validation and original authored knot-event timing preserve parity. Windows trusted and WSL strict each pass 91 baked samples across five independent fixtures, 5 explicit-time snapshots, 5 source-free caches and all five byte-identical cross-platform cache hashes; maximum native/baked position difference 2.93031e-06 m. Four physical Windows GPU cache-render runs yield 12 distinct temporal checkpoints. This closes bounded mapped baked/native parity, not full production qualification. Cross-partition synchronized editor changes, broader source semantics, strict Windows, physical Linux graphics and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 15 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_15.md).

## Scene interchange Batch 16 (2026-12-23)

Batch 16 retains one native GLB node/mesh and logical weights channel per actual USD morph source mesh across multiple material primitives, not one override per subset. Source path groups preserve separate materials, skin/rigid binding and independent same-name drivers. Windows and strict WSL each pass 55 native pose checks, 14 signed edits, 31 baked/native checks and 212 shared source seam vertices with zero printed positional gaps; both cases have byte-identical GLB/character/cache packages across platforms. Four actual Vulkan/D3D12 resident GPU edit/reset/Undo proofs pass with visible changes in all three material colors. This closes bounded partition synchronization, not full production readiness. General transform/shader/composition, source authoring, host security, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 16 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_16.md).

## Scene interchange Batch 17 (2026-12-23)

Batch 17 preserves bounded USD rigid/morph animated xform stacks through native exact operation chains: animated paired pivots, vector/axis TRS, orient inverses, all six Euler orders and multi-turn rotation subdivision, static affine shear and reset hierarchy inheritance. Windows and strict WSL each pass 1664 independent source/native matrix comparisons, 104 native pose checks, 14 logical edits and 32 baked/native samples, with max matrix scalar error 9.2194e-07; both GLB/character/cache outputs byte-identical. Eight physical Windows Vulkan/D3D12 readback and resident editor runs pass, max CPU/GPU component difference 1.19209e-07; six prior fixtures per OS preserve exact artifact hashes. Animated skinned ancestry and nonrepresentable animated matrix/inverse scale remain outside the bounded native lane, and full production gates stay open. BAP-F004/F005/F006 remain unchecked. [Batch 17 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_17.md).

## Scene interchange Batch 18 (2026-12-23)

Batch 18 qualifies animated USD skeleton-root ancestry and nonidentity geometry bind in the bounded classicLinear native lane: skeleton world moves once, reset and shared carrier preserve independent palettes, mapped sparse/eight-weight rig animation, constant-influence mesh, linked material morphs and rigid siblings. Windows and strict WSL each pass 7540 source/native joint/world matrix comparisons, 298 native pose samples, 21 logical edits, 142 baked/native checks and 194880 exact cache-to-baked-GLB triangle corners. All three native GLB/character outputs match across OSes; two baked cache hashes differ but exhaustive decoded max position difference is 2.63418e-09 m with exact topology/materials. Twelve real Vulkan/D3D12 GPU runs pass with maximum CPU/GPU component difference 2.38419e-07. This closes bounded moving skeletal ancestry, not full production readiness. Inherited binding, face-varying normals, DQS, source semantics, strict Windows, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 18 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_18.md).

## Scene interchange Batch 19 (2026-12-23)

Batch 19 qualifies inherited USD classicLinear skeleton/animation relationships and authored face-varying normals, including indexed normal primvars, shared-point hard edges, sparse mapped palettes, nonidentity skin bind, signed logical morph changes, and reversed winding. Across Windows and strict WSL, 112 native pose samples, 24 edits, 114,240 native triangle corners, 64 baked samples and 53,760 exact decoded cache/GLB corners pass; 48 transactional rejection cases. Eight actual native Vulkan/D3D12 runs pass (max CPU/GPU component error 2.38419e-07). Direct and inherited binding GLBs match; native cross-platform bytes match. This closes the bounded relationship and hard-normal gate, not universal format support; broader skin/animation inheritance, DQS, independent corpus, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 19 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_19.md).

## Scene interchange Batch 20 (2026-12-23)

Batch 20 qualifies inherited USD classicLinear joint palettes, indices, weights, affine geometry binds and skinning method, including split providers, shared constant influence rows, local overrides, preserved hard-edge normals and mapped eight-weight rigs. Windows and strict WSL pass 40 inherited owner checks, 1528 authored point influence rows, 112 native pose samples, 24 edits, 116,688 native triangle corners, 64 baked samples and 54,912 exact decoded cache/GLB corners. 80 transactional rejection cases and eight actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07); direct-to-inherited registry reimport retains cooked hash and overlay but records distinct source revisions, failed reimport retains active, rollback plays source-free. This closes the bounded skin attribute gate, not universal format support; indexed influences, DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 20 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_20.md).

## Scene interchange Batch 21 (2026-12-23)

Batch 21 qualifies indexed USD classicLinear joint-index/weight row primvars and inherited morph-only animation, including independent inherited tables, shared constant influences, mixed indexed/unindexed streams, nearest override and independent logical morph controls. Windows and strict WSL pass 28 indexed attribute accesses, 3718 authored row indices, 12 morph-only animation target checks, 246 native pose samples, 108 edits, 241,848 native corners, 150 baked samples and 102,744 exact decoded cache/GLB corners. 116 transactional rejection cases and sixteen actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07). Direct/expanded-to-indexed/inherited registry reimport retains cooked hash/overlay while recording distinct source revisions; invalid index reimport and source-free rollback pass. This closes the bounded indexed influence/morph-only gate, not universal format support; DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 21 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_21.md).

## Scene interchange Batch 22 (2026-12-23)

Batch 22 qualifies native rigid DQS (CPU, actual Vulkan/D3D12 GPU plus resident PBR) and explicit positive-affine SDK DQS baked caches, with per-mesh policy and version-6 cooked assets; prior LBS bytes preserved. Deterministic heaviest-joint hemisphere sign masks resolve near-180-degree GPU precision ambiguity. Across Windows and strict WSL 102 native poses, 12 signed edits, 8,208 native corners and 6,048 exact cache/GLB corners pass; 24 malformed inputs reject. Six native and four baked GPU rendering runs pass; max CPU/GPU component error 2.68221e-07. Cross-platform numeric equivalence verified rather than byte identity. Native nonrigid DQS and broader production gates still open; use explicit SDK bake for nonrigid DQS. [Batch 22 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_22.md).


## Scene interchange Batch 23 (2026-12-23)

Bounded static USD texture-coordinate graphs and material-specific UV charts are implemented and qualified: up to eight chained transforms and eight named charts across partitions, one effective chart/transform per native material part, positive-axis-aligned normal-map scale/translation. 24 real four-container imports across Windows/WSL, 18 malformed refusals, 24 tangent checks, 10 legacy regression passes, 12 native Vulkan/D3D12 renders with six graph/control pairs and six cross-backend pairs all pixel-identical; maximum UV error 2.9496e-8. Strict WSL self-contained USDZ qualified; arbitrary shader networks, animated/per-map UVs, physical Linux GPU and final full-format production gates remain open. See [Batch 23 report](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_23.md) and [proof](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch23-results.json).


## Scene interchange Batch 24 (2026-12-23)

Blender 5.2.2 and 5.3.0 trusted-authoring bridge now converts bounded named relative shape-key animation into native editable .bchar, standalone or mixed with skeletal animation. 68 actual Windows/WSL host checks, exact cross-host native asset bytes, maximum source geometry error 1.491e-7 m, 8 actual native Vulkan/D3D12 runs with 5.96046e-8 CPU/GPU error and exact morph undo pixels. Legacy Blender checks passed. Static/absolute/masked/muted/nonlinear shapes, drivers/NLA, tangent-space normal maps and hostile input remain refused. [Detailed Batch 24 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_24.md).

## Scene interchange Batch 25 (2026-12-23)

Pinned native Ogawa Alembic SDK now expands bounded archive-local acyclic mesh/hierarchy instances with use-site transforms, inherited visibility, distinct part/face-set paths and reflected winding. Actual Windows MSVC + strict WSL native cook, independent exact decoded-cache oracle, identical 1,635-byte cache, old malformed corpus unchanged, 2 source-free Vulkan/D3D12 streams with exact paired frame hashes. Missing/cyclic/expanding targets refuse. Not hardware instancing or general nontriangle schema support. [Detailed Batch 25 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_25.md). BAP-F004/F005/F006 remain open pending final release gates.

## Scene interchange Batch 26 (2026-12-23)

Corrected a full Windows renderer link regression by making the renderer own its DQS deformation library dependency. The full Windows CI-equivalent build and 40/40 smoke tests, full Ubuntu WSL CPU build and 42/42 tests, static-CRT audit, 13 source-free headless assets and package/corpus checks pass locally. Strict Linux worker monitoring now continues after stdout/stderr close until process exit; pre-fix regression reproduced, 9/9 isolation tests on each Ubuntu/Kali WSL, actual pinned USD supervisor and Alembic visibility tests passed. Windows strict mode still refuses; periodic staged-output cap is not a disk quota. Exact new hosted CI and broader production gates remain open. [Detailed Batch 26 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_26.md).

## Scene interchange Batch 27 (2026-12-23)

Fresh, manifest-verified ZIP release candidates cover 30 native cooked assets, retaining the 19-asset prior corpus and adding 11 recent DQS, indexed morph, material-UV, Blender shape-key and Alembic instance assets. Every asset is tested by the corrected inventory-driven verifier; same-stem cache/character launchers now have unique names. 131/131 Windows checks (including real Vulkan and D3D12 playback) and 44/44 Ubuntu WSL CPU checks pass. Both .bchar and .bgcache corruption are refused; 27/30 cross-platform cooked hashes match, with the three prior DQS numeric-equivalent but nonidentical outputs retained explicitly. Packages are source-free, not a clean independent physical hardware deployment. Full production gates remain open for strict Windows/Blender source isolation, breadth of unsupported source semantics, physical Linux graphics, independent clean-machine/performance qualification and upcoming exact-revision hosted CI. [Detailed Batch 27 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_27.md).

## Scene interchange Batches 28–29 (2026-12-23)

Real native cache and character latency profiling adds bounded 100–2000 iteration modes, 30 warmup frames, measured CPU stage/pose/render/deform wall times and serial-matched renderer GPU Frame-scope p50/p99/max. Fixed missed GPU samples by draining every completed timestamp, requiring exact sample coverage; separates retained static playback from explicitly forced restaging. 31/31 Windows and 11/11 WSL functional qualification, 20 total 180-frame Windows native Vulkan/D3D12 timing runs with complete 3,600 GPU observations, plus 4 post-hardening native 100-frame checks and 42/42 matching prior capture images. Warehouse Blender resident GPU skin CPU-wall p50 0.779 ms Vulkan / 0.572 ms D3D12 versus CPU skin 10.592 / 10.556 ms. G-05 gains bounded real timing evidence, not displayed FPS, peak process memory or broad target budgets. Batch 26–27 exact hosted CI all green; BAP-F004/F005/F006 remain open for broader semantics, real isolation, independent clean machine and physical Linux graphics. [Batch 28](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_28.md) | [Batch 29](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_29.md).


## Core audit repair batch 1 (2026-12-29)

Three independent core findings received scoped repairs and native Release
regressions: GI worker lifetime (A7-CPU-01), FrameArena ownership transfers
(A3-ARENA-01), and camera numeric state validation (A3-MATH-01). The focused
CTests passed 3/3; camera and arena also passed strict GCC ASan/UBSan checks.
The GI worker's normal immutable-snapshot and restart tests passed, with
compile-time ownership-contract checks. Legacy valid camera arithmetic is
preserved; directly authored invalid poses have an explicit checked view API.
This does not qualify every caller or unrelated camera feature gap.

The previous WARP shader repair's repository-integrity run discovered a stale
shader provenance inventory. The full existing compiler suite was rerun, the
offline archive was independently matched to all 127 exact HLSL identities,
and only the two reviewed changed shader fingerprints and offline inventory
were refreshed. All 226 SPIR-V modules retain exact compiler coverage.
Five shader inventory tests passed. The previous WARP source commit passed hosted WARP (5/5, cloud 2.09 s), Lavapipe and SwiftShader.
The new core batch still awaits hosted qualification. No fence deadlines or qualification checks were relaxed.


## Core audit repair batch 2 (2026-12-29)

A3-SCENE-02 was already structurally repaired by slot reservation before
publication; the ordinary scene test now qualifies twelve deterministic
allocation-failure cases, including unchanged scene state, preserved caller
output, and successful retry. Native Release and GCC ASan/UBSan passed.
The test-only allocation fixture does not change production allocation policy.

A5-F-26 and A5-F-27: default adaptive sweep replaces default all-pairs contact
gather in the bounded rotating CPU world; small worlds and the explicit
reference remain supported. Default capacity now uses the existing 96-body
limit, with checked admission reasons, configurable smaller limits, stable IDs
and compatibility for optional-return callers. Nine strict GCC suites and all 33 standalone Windows CTests passed (6.33 s).
The 96-body/120-tick sparse comparison measured zero candidate-pair visits
versus 2,188,800 with exact poses and contact-state agreement, not a time or
physical GPU claim.

The first batch on c53a621 passed its exact hosted Windows, GCC and Clang
camera, arena and GI scene tests; camera and arena also passed hosted
ASan/UBSan. Repository integrity and Pages passed. Those three scoped
findings are now verified; unrelated scene-interchange qualification is tracked
separately. The new batch's hosted qualification remains pending.

## Core audit batch 2 CI follow-up (2026-12-29)

Exact Batch 2 commit 9928b3e passed seven of eight hosted workflows, including
scene interchange and 36/36 standalone CPU physics tests (rigid and contact
gather included). A5-F-26 and A5-F-27 are qualified in their scoped CPU suite.
The optimized GCC scene test failed at compile time when GCC inlined one side
of a matched replacement allocation pair. Both replacement boundaries now
remain out of GCC inlining; no compiler warnings, tests or gates are disabled.
Reproduced with GCC 15.2 at -O3 -Werror, then passed the full optimized scene
test and native MSVC scene CTest. A3-SCENE-02 remains pending hosted GCC
qualification. No production allocation changes or physical GPU claim.

## Core audit repair batch 3 (2026-12-29)

- CORE-01: Scene mesh identity includes both the stored object pointer and shared
  owner; replacing two distinct aliasing mesh objects now advances the mesh
  revision seen by renderer caches, without changing topology. Four focused
  checks, native scene test, strict optimized GCC and ASan/UBSan pass. No
  physical GPU framebuffer or performance claim.
- A3-STEP-01: valid default clock, checked nonthrowing configuration and frame
  advance with transactional failure, legacy exception-enabled behavior kept.
  Win32 workbench uses checked advancement. Strict GCC runtime 73 checks, four
  dependent suites, isolated clock-only exception-disabled smoke and all 35
  Windows standalone tests (including two optional workbench smokes) pass. This
  does not make the entire game or replay engine exception-free.
- CORE-03: OBJ terminal continuation splicing supports LF and CRLF, including
  adjoining tokens, with existing logical-line budget and first-line diagnostic.
  Exact wrapped/unwrapped ordinary geometry and metadata parity, native OBJ/MTL
  and mesh import tests; strict GCC syntax check (WSL linked OBJ suite not run
  because libturbojpeg unavailable).

Exact prior 09dfd9f all six hosted workflows pass, including GCC scene under
both 74/74 and 29/29 gates. A3-SCENE-02 promoted to scoped verified. New batch
remains locally verified pending hosted qualification.


## Core audit repair batch 4 (2026-12-29)

Exact Batch 3 commit fdd6a73 passed all nine hosted workflows, including
Windows 89/89, Linux GCC and Clang native import/scene gates, 21/21
sanitizer tests and 36/36 standalone 2D tests. CORE-01, CORE-03 and
A3-STEP-01 are promoted to scoped verified.

- BE-006: checked forward-Z projection leaves the previous matrix unchanged
  on invalid parameters, rejects nonfinite/degenerate coefficients and handles
  representable depth product overflow/underflow; valid conventional inputs
  preserve arithmetic. Legacy zero sentinel remains documented. Native and
  browser viewport updates use the checked path. Native math, strict GCC
  and ASan/UBSan tests passed.
- A5-F-33: remove two original full-mesh copies and move the unsplit candidate.
  Successful stitching now makes four rather than six to eight full mesh copies;
  ordinary coarse/fine and matching boundary cases preserve exact geometry,
  materials, stream data and in-place aliasing behavior. Native LOD transition,
  strict GCC and ASan/UBSan passed. This is a source-level copy count, not FPS.
- A5-F-32: compute inverse-transpose joint cofactors and determinant once for
  each palette matrix rather than each weighted vertex influence. Preserve
  weighted arithmetic order and allow singular unused joints as before.
  Ordinary 4/8-slot shear/reflection and large shared palette checks, including
  65,536 vertices and 256 joints. 262,144 old basis evaluations versus 256 new
  for that fixture. Strict GCC and ASan/UBSan passed. Isolated A/B on eight
  animated frames compared 6,815,744 float values bit-exact; seven alternating
  pairs had median 11.96 ms before versus 10.81 ms after (9.6% lower). This is
  one CPU deformation fixture, not a whole-renderer timing claim.

These repairs remain locally verified pending hosted qualification. No
physical GPU performance or image fidelity claim is made for this batch.


## Black Echo audio foundation (2026-12-29)

Kia identified the lack of a first-party audio subsystem and authorized a
dedicated project. Black Echo V1 starts with a bounded stereo PCM mixer and
separate roadmap for device output, streaming, spatialization, reflections
and environmental acoustics. Owner-serialized voice control and immutable
caller-owned clips keep the render path free of allocation/lock calls;
211 synthetic checks exercise exact mixing, stop/reuse, loops, clipping,
invalid controls, block partition equivalence and maximum capacity.
Standalone strict GCC including exception-disabled compilation, ASan/UBSan
with leak detection, and both native and CPU-only Windows CMake builds/CTest pass. This does not
qualify device playback, latency, concurrent control, real-time scheduling,
hardware or acoustic fidelity. Added explicit Windows, portable CPU,
sanitizer and architecture CI gate membership. [Roadmap](BLACK_ECHO_AUDIO_ROADMAP.md).


## Black Echo Windows audio output (2026-12-29)

Shared-mode event-driven WASAPI renderer with a finite owner-thread playback
contract, fixed scratch, bounded waits, explicit HRESULT/stage/queue telemetry.
First compile exposed a Win32 CreateEvent macro collision with an enum value;
renamed the value and rebuilt rather than suppressing diagnostics. Native
and CPU-only Windows builds passed 2/2 CTests (211 mixer and 9 WASAPI
contract checks), then actual shared
endpoint submission and drain passed at 48 kHz (24,000 frames) and 44.1 kHz
(22,050 frames, endpoint mix 48 kHz stereo). One empty-padding observation in
the first run is not an underrun measurement. No acoustic capture, latency
measurement, continuous game audio service, HRTF, or environmental acoustics
claim. Device test is opt-in; the hosted Windows gate includes the no-device
contract (91 tests). See [Black Echo roadmap](BLACK_ECHO_AUDIO_ROADMAP.md).


## Black Echo continuous audio and control queue (2026-12-29)

Published initial mixer and WASAPI checkpoints at 80ed817 after the prior
Windows CI completed. Continuous owner-thread playback uses the same WASAPI
device path; a fixed-capacity SPSC command queue transfers producer-validated
immutable clips and voice controls without callback locks, allocations or
sample rescans. Explicit queue-full rejection, logical IDs, bounded batches
and sticky stop/drain. Existing finite playback API retained. Initial test
compile caught malformed newline escapes; corrected and reran, no tests disabled.
Both Windows configurations passed 2/2 (371 mixer/control and 10 WASAPI checks);
strict GCC including exception-disabled, ASan/UBSan and TSan passed. 30,000
ordered inter-thread commands accepted/applied, no rejects. Actual continuous
device playback 25,632 frames, three commands applied/zero rejected, stop and
drain successful. Both finite rates rechecked. Hosted TSan includes audio CPU
tests with instrumentation evidence. The queue is single-producer/single-
consumer; caller owns thread and clip lifetime. No acoustic, low-latency,
device hotplug, scene integration or GPU performance claim.


## Black Echo positional stereo reference (2026-12-29)

Published continuous playback at 21a446a after prior 80ed817 Windows
workflow succeeded (10/11 hosted, interchange still running at publication).
Added listener basis preparation and point-emitter evaluation, robust finite
double distance, near-radius center continuity, inverse-distance smooth finite
cutoff and opt-in equal-power mono panning; legacy linear balance remains the
default. One validation contract drives mixer, queue and spatial result. Native
and CPU-only Windows passed 2/2 CTests, 4,459 CPU mixer/control/spatial checks
plus 10 WASAPI contract checks. Strict GCC exception-disabled, ASan/UBSan and
TSan passed. Geometry-independent 721-angle energy oracle and 221-distance
monotonic checks. Actual Windows moving-emitter output 55,392 frames drained,
14 controls applied/0 rejected. No acoustic capture, HRTF, elevation or
front/back binaural cues, scene integration, sample smoothing, Doppler,
occlusion or GPU qualification. Hosted TSan instrumentation includes spatial
source. Next: smooth source/control changes, Doppler and geometric propagation.

## Black Echo playback rate and Doppler (2026-12-30)

Original D: checkout became inaccessible on December 29; no substitute
checkout or divergent push was created. Exact local 1b30892 recovered and
published December 30. Added playback rate and sample-cadence gain/pitch
transitions, fractional linear interpolation, bounded radial velocity Doppler,
legacy defaults and shared queue validation. 4,651 synthetic CPU checks plus
10 no-device WASAPI contracts: strict GCC, exception-disabled, ASan/UBSan,
TSan and both Windows Release targets passed. No new real-device measurement,
no anti-aliasing or acoustic quality claim. Next: CPU direct-path occlusion
and bounded reflection reference. Hosted spatial qualification is separate.

## Black Echo geometric direct-path occlusion (2026-12-30)

Implemented bounded 4,096-volume segment clipping and thickness-dependent
material attenuation, with a warm per-channel 1 kHz one-pole high-band
reference shelf and smoothed queue updates. Tests: 5,111 synthetic CPU
checks, strict GCC exception-disabled, ASan/UBSan, TSan, both native and
CPU-only Windows 2/2 audio CTests. Real Windows occlusion smoke completed
52,896 frames, 7 blocked/6 clear positions, 14 commands applied/0 rejected
and queue drain. No acoustic capture, full scene geometry, reflection,
reverberation or GPU claim. Next: first-reflection path and delay reference.

## Black Echo first-order reflection reference (2026-12-30)

Prior spatial 1b30892 passed 11/11 hosted workflows (Windows 91/91).
Published Doppler and occlusion through bc9cbdd and started separate CI.
Added finite planar image-source paths with material transmission over
both legs, earliest eight arrivals, excess delay capped at 250 ms,
fractional streaming wet delay and independent band filtering.
10,296 CPU checks, strict GCC exception-disabled, ASan/UBSan, TSan and
both Windows 2/2 CTests passed. Actual shared endpoint accepted/drained
36,000 frames of a geometry-derived diagnostic PCM clip, two path delays
64.3825 and 110.933 ms. No native scene integration, live voice reflection
routing or measured acoustic quality yet. Next: per-voice reflection
history, safe tap transitions and tail lifetime.

## Black Echo live voice reflection routing (2026-12-30)

Integrated optional caller-owned reflection history with MixerV1 voice
lifecycle and the SPSC queue. Eight fractional taps per voice, sample-cadence
delay/gain/filter interpolation, warm history with stale-read guards,
normal dry completion and Release preserve bounded echo tails while Stop
remains immediate. 12,576 CPU numeric/control checks, strict GCC
exception-disabled, ASan/UBSan, TSan and both Windows audio CTests passed.
Actual --live-reflection device smoke: 49,632 frames drained, 7 controls
applied/0 rejected. No acoustic capture, automatic scene binding or full
room simulation. Next: bounded room reverberation and scene integration.

## Editor outline correction and public issue follow-up (2026-12-30)

Three scoped prior core findings (BE-006, A5-F-32, A5-F-33) promoted after
exact Windows and unchanged-source GCC/Clang qualification. User requested
repair of GitHub issues. #10: original algorithm manufactured internal
depth-hole contours; synthetic irregular source went from 100 fragments
to zero without weakening depth rejection. 18,106 gizmo checks, focused
ASan/UBSan, and D3D12 WARP / D3D12 / Vulkan supported-mode full editor probes
passed with exact 3,720,804 framebuffer bytes restored. Default GPU culling
initially caused the independent vertex-color mode gate to reject; recorded
and qualified in the supported editor lane. #7/#8 remain investigations;
#9 remains upstream-blocked (13.0.0 latest stable on PyPI, 13.1.0 planned
January 2; not a verified patched release). #11 is an aggregate tracker.
