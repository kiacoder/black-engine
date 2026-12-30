# Black Engine — current implementation status

## 30 December 2026 - Black Echo room reverberation and Scene audio

Black Echo now has four-delay late-room DSP, per-voice sends, smooth global presets and bounded tails. Actual Scene generation/revision-safe listener/emitter bindings, material-box occlusion, authored reflective faces and room-zone selection are available on the game side. 45,537 synthetic CPU checks passed strict GCC, ASan/UBSan and TSan; both native and CPU-only Windows 3/3 CTests passed, and an actual shared endpoint rendered/drained 48,000 room-reverb frames. Previous audio entries below are dated history. Automatic editor serialization, HRTF, streaming and non-Windows output are separate milestones. [Audio roadmap](BLACK_ECHO_AUDIO_ROADMAP.md).

## 30 December 2026 - terrain and foliage path qualification

Native opaque lossless cluster and ordinary alpha-cutout fixtures passed on D3D12/Vulkan; actual legacy sloping GPU-atlas all-base/mixed/far CPU selection and strict near image/depth matched both APIs. The shadow-enabled v47 historical five-camera replay on an unpublished integrated candidate now passed 10/10 exact ordinary/clustered images and all 10 cross-backend thresholds (maximum MAE .067279, .847174% affected pixels). The separate local shadow candidate passed 29/31 native tests; two strict D3D12 curved tests remain failing. No code fix claimed or released. See [GPU qualification handoff](GPU_QUALIFICATION_HANDOFF_2026-12-30.md) and [Black-Mesh evidence](../research/BLACK_MESH_FINDINGS.md).

## 30 December 2026 - selection contour repair

Editor outline boundaries are derived from the projected source union before
depth rejection. Synthetic regression: 100 interior fragments to zero,
with hidden samples still rejected. Complete local editor-render probes
passed on D3D12 WARP and D3D12/Vulkan native supported editor mode;
controlled irregular framebuffer restoration exact. Published as 8874d8a;
all 6/6 triggered hosted workflows passed. Original rock/camera unreplayed; see [editor guide](BLACK_ENGINE_EDITOR.md).

## 30 December 2026 - Black Echo live voice reflections

Up to eight taps per voice use opt-in caller-owned history, fractional
delay/gain/filter transitions and independent wet paths. Natural end and
Release drain the reflection tail, while Stop remains immediate. 12,576
CPU checks and native/portable Windows CTests passed; live shared output
drained 49,632 frames, 7 commands applied and no rejects. Native Scene
binding and late room reverb remain separate. [Audio roadmap](BLACK_ECHO_AUDIO_ROADMAP.md).

## 30 December 2026 - Black Echo first-reflection reference

Finite planar image-source paths support up to eight earliest arrivals,
material loss along both legs, directional panning and fractional wet-only
delay through 250 ms. 10,296 CPU checks and native/portable Windows CTests
passed; geometry-derived diagnostic playback drained 36,000 frames with
two echoes delayed 64.3825 and 110.933 ms. Live per-voice echo rendering and
scene binding remain next. [Audio roadmap](BLACK_ECHO_AUDIO_ROADMAP.md).

## 30 December 2026 - Black Echo direct-path acoustics

Finite listener-emitter segment clipping against up to 4,096 authored
material boxes provides thickness-based broad-band transmission and
high-frequency muffling. The CPU mixer smoothly applies the two-band
reference; 5,111 numeric/control checks and both Windows audio CTests
passed, with actual shared endpoint streaming (52,896 submitted/drained
frames, 14 controls, zero rejects). Native Scene binding and reflections
are not implemented; see the [audio roadmap](BLACK_ECHO_AUDIO_ROADMAP.md).

## 30 December 2026 - Black Echo transitions and Doppler

Playback-speed control (0.25-4), bounded sample-by-sample gain/pitch ramps and
velocity-based Doppler are available through the existing game command queue.
4,651 synthetic CPU checks passed strict GCC, ASan/UBSan and TSan; both native
and CPU-only Windows Release passed 2/2 audio CTests. No new hardware endpoint
or acoustic quality claim; geometric occlusion and reflections are next.
See the [audio roadmap](BLACK_ECHO_AUDIO_ROADMAP.md).

## 29 December 2026 — Black Echo audio foundation, Windows output and spatial control

The first dedicated audio module is a portable device-independent stereo PCM
mixer supporting 64 voices, gain/pan, looping and fixed-storage block output.
Strict GCC, sanitizer, and native/CPU-only Windows tests passed 211 synthetic PCM checks. This is audio
DSP foundation with Windows shared-mode playback now verified for two finite diagnostic streams. Continuous WASAPI output now supports one game producer and one audio-owner thread, a bounded 128-entry control queue, prevalidated immutable clips and explicit stop/drain. A real device start/gain/pan/stop sequence and 30,000-command CPU concurrency test passed. The first spatial model computes listener-relative stereo pan and inverse-distance attenuation with a smooth audible-range cutoff; a moving mono emitter passed an actual Windows endpoint smoke. This is not binaural HRTF, geometric acoustics or an integrated scene audio service.
[Black Echo roadmap](BLACK_ECHO_AUDIO_ROADMAP.md) defines subsequent stages.
Core Batch 3 passed nine hosted workflows; Batch 4 (437d219) passed local
native 4/4, strict GCC and sanitizers and is awaiting hosted qualification.

## 29 December 2026 — native authoring and project files

The Windows source editor now has hierarchy, independently editable Horizon props, actual 3D transform handles, searchable and reusable portable assets, V5 standalone projects and V7/V8 managed multi-scene projects, independent recovery snapshots and background save/open/switch jobs. The full CPU Horizon fixture has 3,492 entities including the player, with 3,415 sources; exact V8 storage/encode and lazy-open measurements are detailed in [the editor guide](BLACK_ENGINE_EDITOR.md) and [public benchmarks](PUBLIC_BENCHMARKS.md). Native MSVC, eight scoped CTests and WARP exact framebuffer comparisons passed on the local editor source. The merged source then built a 21,340,672-byte verification executable and passed 11/11 scoped CTests, actual native editor/WARP/Horizon asset preflight (exit 0), and exact 3,720,804-byte reference/V5/V8/switch/recovery framebuffer comparisons. The expanded 89-test Windows CI gate has not yet run on the merged source. The local RTX 4060 D3D12 Project Horizon first frame opened on December 29. This is not a comprehensive physical-GPU or merged-source hosted CI pass. The [public issue register](PUBLIC_ISSUES.md) is the current issue inventory.

The published renderer optimization PR [#5](https://github.com/kiacoder/black-engine/pull/5) merged at [efb1912](https://github.com/kiacoder/black-engine/commit/efb1912163eda8f45ffe0e559c5cf57f439f7da1), with 11/11 applicable post-merge checks recorded on December 28. Security review PR [#6](https://github.com/kiacoder/black-engine/pull/6) merged at [a940375](https://github.com/kiacoder/black-engine/commit/a9403752668d83883ca039a8d3e17b78c953294f). The HZB oracle alert was confirmed fixed; the three Pillow alert manifestations remained blocked upstream at the dated review. See [security review](BLACK_ENGINE_SECURITY_REVIEW_20261228.md). The [public CI status page](https://kiacoder.github.io/black-engine/) and [GitHub Actions](https://github.com/kiacoder/black-engine/actions) provide live revision-specific status.

Current development checkpoint: **30 December 2026**. Published qualification is revision-specific; earlier verified reports are retained below. Development preview, not production release. The declared engine project version is **0.1.0**; preview tags, Project Horizon demo versions, subsystem milestones and format revisions are separate identities. [Version policy](VERSION_POLICY.md).

This is the concise, current cross-system status. Detailed dated evidence belongs in its own report, not another copy of a handoff. [Complete prior working document (immutable e1d3afd snapshot)](https://github.com/kiacoder/black-engine/blob/e1d3afdffc1025fbf0e6158078aacc08f8670aaa/docs/CURRENT_STATUS.md) preserves all earlier status detail, measurements and unresolved observations.

## 26 December 2026 scoped engineering follow-up

Eight-influence Black-Mesh assets now have an explicit, end-to-end CPU clustering/QEM/BSX/streamed GPU deformation path and a bounded multi-actor Legacy flat-color Scene API. Verified local software WARP raster comparisons: 24 paired frames, 221,184/221,184 exact pixels across ordinary LBS, inverse-transpose LBS and DQS. Per-actor LOD/culling and independent shared-owner generation reuse are qualified. This is not a full native Horizon/physical GPU parity claim; latest hosted qualification is tracked separately. [Detailed implementation, limits and evidence](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md#streamed-animated-multi-instance-scene-batch-33-2026-12-26).

## Published verification

At [f8fb86a](https://github.com/kiacoder/black-engine/commit/f8fb86afa3c197a488843c3e8e46faa9ade8b6d8), all five applicable workflows passed **10/10 jobs**: [Linux](https://github.com/kiacoder/black-engine/actions/runs/51829483581) 2/2, [repository integrity](https://github.com/kiacoder/black-engine/actions/runs/51829483503) 2/2, [sanitizers](https://github.com/kiacoder/black-engine/actions/runs/51829483527) 1/1, [Windows](https://github.com/kiacoder/black-engine/actions/runs/51829483526) 2/2 and [interchange](https://github.com/kiacoder/black-engine/actions/runs/51829483528) 3/3. The final accessibility-only push did not trigger browser CI; [73c9780 browser workflow](https://github.com/kiacoder/black-engine/actions/runs/51828742129) passed 7/7. Hosted capability skips are not physical graphics passes.

The 24–25 December audit cycle closed 100/179 scoped findings; 79 remain visible after retiring the verified fixes (GPU 35, Core 44). WEB 15/15, APP 18/18, TEST 11/11, DOC 14/14, REPO 15/15 at this checkpoint. See the [complete engineering retrospective](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md).

Earlier exact source e1d3afd passed **13/13 jobs** across four workflows:

| Gate | Result | Scope |
| --- | ---: | --- |
| [Browser WASM](https://github.com/kiacoder/black-engine/actions/runs/51797577059) | 7/7 | Both SDKs compile/link, four real hosted WebGL previews, explicit hosted WebGPU graphics skips |
| [Windows build and CPU smoke](https://github.com/kiacoder/black-engine/actions/runs/51797577175) | 1/1 | MSVC build / CPU tests and headless package |
| [Linux research](https://github.com/kiacoder/black-engine/actions/runs/51797577124) | 2/2 | GCC/Clang, CPU and software Vulkan X11/Wayland presentation |
| [Scene interchange](https://github.com/kiacoder/black-engine/actions/runs/51797577189) | 3/3 | GCC/Clang/MSVC SDK and cooked runtime qualification |

### Browser preview

The WebGL 1, WebGL 2 and WebGPU targets are explicitly **experimental RHI sample previews**, not native Black-Mesh/Horizon/PBR parity. Both Emscripten 4.0.9 and 7.0.0 compile/link all three. Actual local Chrome WebGPU rendering of the two exact, hash-verified CI-produced artifacts (artifact IDs 17853381274 for 4.0.9 and 17853226533 for 7.0.0; downloads require account access and are retention-limited) passed all eight scenarios, including pixels, 34 draws, resize, input, and fresh readback. The three hosted WebGPU graphics steps were skipped on unavailable adapters, not counted as graphics passes. The original preview-scope web audit is verified; production native parity remains open. See [platform guide](PLATFORM_BUILD.md#experimental-browser-preview) and [hosting contract](RHI_HOSTING_CONTRACT.md).

### Native RHI

- Windows Vulkan and D3D12 are primary graphics targets; actual native pixel, resize, HDR, fence and teardown suites pass on the documented adapters. D3D9, D3D11 and OpenGL are reduced-scope backends, not native feature equivalents.
- Recent targeted repairs include completion-protected staging/arenas, native encoder cancellation/recovery, independent renderer transform observations, shared-owner LOD cache, cached legacy view/UBO allocation, explicit retirement and optional-resource contracts, and checked shader/texture lease handling. The public issue register and dated test logs distinguish these individual verified fixes from open architecture and hardware qualification.
- The historical intermittent Intel D3D12 crash (BE-001) is **not conclusively attributed or closed**; repeated symbolized native Intel/NVIDIA checks have not reproduced it. Intel Vulkan physical graphics remains unqualified. [Known failures](KNOWN_FAILURES.md).
- Linux CPU and software Vulkan WSI probes pass on GCC and Clang; full native renderer and physical Linux GPU remain unqualified. [Linux capability status](BLACK_ENGINE_LINUX_CAPABILITY_STATUS.md).

## Feature scope

| Area | Verified scoped implementation | Remaining qualification |
| --- | --- | --- |
| Black-Mesh | Static virtual geometry pipeline; native clustered geometry, GPU LOD, indirect drawing and streamed-page facilities. Accepted shared-static workload: one 32,768-triangle asset × 320 instances = 10,485,760 **effective** source triangles before selection. | Unique-geometry scalability, arbitrary production content/deformation, native streamed PBR, measured matched-workload comparison; no Nanite parity or superiority claim. |
| Black-Horizon | Native lighting, PBR, atmosphere, shadow and HDR experiments with documented actual captures and CPU/GPU oracles. BVG current-scene V58 is a diagnostic 60/68 original, 61/71 expanded; V46 accepted experimental baseline. | Production timing, residual lighting masks, general GI/reflections/atmosphere coverage; no promotion or gameplay FPS claim. |
| 2D / physics | First-party CPU sprite/tiles, deterministic fixed-step simulation, collisions and replay tooling; hardware parity is per-feature. | Remaining reported physics/2D audit findings and complete GPU parity; standalone Crate Lab references are not the first-party general solver. |
| Native asset import | Owner-approved essential GLB/glTF/FBX/OBJ/MTL supported-profile milestone; JPEG, material maps, native skeletal/morph evaluation, rigged playback and cooking under documented limitations. | Full conformance, arbitrary authoring, semantic extensions and physical Linux GPU. |
| Scene interchange | USD native/strict bridge, Blender pinned bridge, Alembic optional native Ogawa or SDK bridge, cooked caches and controlled native samples. | Full format/scene fidelity, broad authoring, runtime isolation and diverse physical device qualification. |
| Editor and AI authoring | Native Windows F2 editor; hierarchical object transforms and search, independent props, bounded history, V5/V7/V8 portable project and asset browser, background save/open/recovery, local native/WARP tests. Historical NVDA 26/26 and high-contrast checks remain documented for the earlier UI. | Full-tool accessibility, broader GPU qualification, arbitrary format import/cooking, global asset identities, asynchronous GPU residency, and general AI Creator remain open. |

Source evidence: [Black-Mesh findings](../research/BLACK_MESH_FINDINGS.md), [BVG evidence](BVG_CURRENT_EVIDENCE.md), [asset milestone Batch 10](BLACK_ASSET_INTERCHANGE_BATCH_10.md), [importer qualification guide](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md), [scene interchange gates](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md), [2D physics](2d/physics2d.md), [3D Crate Lab](3d/crate_lab.md), [v1 release gates](BLACK_ENGINE_V1_RELEASE_GATES.md), [current engineering backlog](BACKEND_OPEN_TASKS.md), [AI research](../wiki/AI-Creator-Research.md).

## Project Horizon release and current source

The sole current public development prerelease is the [Project Horizon mountain-base package](PUBLIC_PREVIEW.md), source d234696, with verified executable attestation, assembled ZIP checksum and extracted CPU asset preflight. It predates the new editor; its earlier gallery is genuine Vulkan capture evidence, not fresh GPU qualification of the released executable.

## Versioned historical observations

Project Horizon **demo checkpoints** v0.27 and v0.32 are dated experiments, not engine semantic versions. Their original captures, mixed results and statistics remain in [Project Horizon findings](PROJECT_HORIZON_FINDINGS.md) and the immutable prior status snapshot linked above. Any newer measurement must specify the scene, hardware, commit, configuration and exact comparison contract.

For immutable dated results and the full project's history: [development history](BLACK_ENGINE_HISTORY.md), [288-commit historical ledger](BLACK_ENGINE_COMMIT_LEDGER_2026-12-22.md), [archive index](archive/INDEX.md). At source checkpoint f8fb86a, 406 commits are reachable, not 406 independent features. The retrospective includes 58 first-parent integration and repair checkpoints dated 24–25 December. Use the live Git commands in the ledger for the present checkout.

## Security and dependency scope

Eight previous CodeQL alerts were repaired and confirmed fixed (not dismissed). One underlying Pillow advisory had multiple alert manifestations at the latest documented security triage; it remains open pending an upstream patched release; the USD decode boundary is hardened and strict tests passed, not represented as a dependency patch. Original engine code is licensed under [0BSD](LICENSING.md); the approved scoped importer libraries and separate isolated reference labs retain their own terms and linked [dependency notices and Article Zero boundaries](MASTER_PLAN.md).

Next work: [active continuation](NEXT.md). Historical raw local capture files are not guaranteed to be present in a public clone; do not infer fresh verification from a historical report.
