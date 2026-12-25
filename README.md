# Black Engine

<img src="design/logos/logo-1-black-cube.png" alt="Black Engine cube logo" width="100">

An independent **C++23 game engine and real-time renderer** for experimenting with GPU-driven geometry, physically based lighting, and game physics. The native renderer targets **Vulkan and Direct3D 12 on Windows x64**. Black Engine is a development preview, not a production-ready engine. The declared engine project version is **0.1.0**; preview tags and Project Horizon demo revisions are separate identifiers. [Version policy](docs/VERSION_POLICY.md).

[Project Horizon preview](#try-the-demo) · [Mountain-base gallery](docs/PROJECT_HORIZON_GALLERY.md) · [Build from source](#build-from-source) · [Documentation](docs/README.md) · [Graphics wiki](wiki/README.md) · [0BSD](LICENSE)

![Black Engine coding time on Hackatime](https://hackatime.hackclub.com/api/v1/badge/U0CSVH31RRS/repo/kiacoder/black-engine)

[![The station under the authored cumulus sky, backed by a steep mountain ridge.](docs/media/project-horizon/ridgeline.jpg)](docs/media/project-horizon/ridgeline.jpg)

*Project Horizon mountain base, rendered in Black Engine on Windows Vulkan. Actual v63 in-engine captures from December 20, 2026. [Explore the 12-image gallery](docs/PROJECT_HORIZON_GALLERY.md).*

## Try the demo

**Project Horizon: mountain-base preview** is the featured Black Engine scene: a playable outpost set among steep mountain ridges and pines, with exterior and interior locations, PBR lighting, and the authored cumulus backdrop.

**[Download Project Horizon for Windows x64 (201 MB ZIP)](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/black-engine-project-horizon-mountain-base-windows-x64.zip)** · [SHA-256 checksums](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/SHA256SUMS-Project-Horizon-20261225.txt) · [Release notes and verification](https://github.com/kiacoder/black-engine/releases/tag/project-horizon-mountain-base-dev-20261225)

[Watch the 27-second silent gallery montage](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/mountain-base-gallery.mp4) · [Download all 12 original full-resolution renders](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/Project-Horizon-Mountain-Base-Renders-20261225.zip) · [Mountain-base gallery](docs/PROJECT_HORIZON_GALLERY.md) · [Run and sky guide](docs/PROJECT_HORIZON_CUMULUS_SKY.md)

Verify the downloaded ZIP against the published checksum, extract the entire folder, then double-click **Black-Engine-Project-Horizon.exe** or **Play Project Horizon.cmd**. The package includes the actual v63 mountain base, 104 GLB models and sky resources; no separate asset download or graphics SDK is required. Windows 10/11 x64 and a compatible Vulkan driver (default) or Direct3D 12-capable GPU are required. The launcher accepts d3d12 for the alternative backend.

**Controls:** WASD move, Shift sprint, Space jump, hold right mouse button to look, R reset. Close the window to exit.

**Development prerelease, December 25, 2026:** the exact ZIP was verified against its published SHA-256, extracted, and passed the executable's CPU-only asset preflight. The [Windows build and engine provenance](https://github.com/kiacoder/black-engine/actions/runs/51809414715) passed for source d234696 (attestation covers the executable, not the assembled ZIP or Windows Authenticode). The packaged executable was not freshly run on the GPU; the gallery and silent montage are actual December 20 Vulkan captures, not live gameplay footage of this package. [Detailed scope](docs/PUBLIC_PREVIEW.md#availability-and-verification).

## 24–25 December 2026 audit repair milestone

The verified source checkpoint [f8fb86a](https://github.com/kiacoder/black-engine/commit/f8fb86afa3c197a488843c3e8e46faa9ade8b6d8) closes **100 of 179** scoped audit findings; 79 records remain for the next audit (GPU 35, Core 44). Web 15/15, application 18/18, tests 11/11, documentation 14/14 and repository 15/15 were verified at their recorded scope. Final native source hosted CI **10/10** applicable jobs; the preceding editor-source browser CI passed 7/7. Historical D3D12 teardown attribution, broader GPU/Core correctness and production release gates remain open.

New **source-build** Windows Scene Editor: press F2 or launch with --editor, then edit live entities, transforms, materials and sky. Real Vulkan/D3D12 changed framebuffer 2/2; portable official NVDA announced 26/26 controls, with normal/active high-contrast keyboard and UI Automation checks. This is a minimal in-memory workflow, not persistent general project authoring. The earlier Horizon download above predates this editor.

[Full engineering retrospective: 58 dated repair/integration commits, precise verification, all 100 closure IDs, mistakes, lessons and future audit checklist](docs/BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md) · [Current implementation](docs/CURRENT_STATUS.md) · [Accessibility](ACCESSIBILITY.md) · [Public GitHub wiki](https://github.com/kiacoder/black-engine/wiki)

## Native interchange lessons and reusable qualification (2026-12-22)

GLB, glTF, FBX, OBJ and MTL are complete at the owner-approved native importer milestone. Ten batches established the validated CPU reference, native GPU residency and ordinary Scene PBR shadow parity, .bchar v2 native glTF curves / FBX event-aware sampling, versioned storage, real Win32 bone-key/weight editability and a verified source-free package. Batch 10 passed 58/58 Windows archive entry checks, 18/18 native tests, 33/33 CPU cases on each OS, and both hosted CI workflows. Full-spec semantics, general persistent retail authoring and physical Linux graphics remain open; the later minimal visible editor is described above.

[Engineering retrospective](docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)

**Founded November 7, 2026** · First functioning prototype documented November 10 · GitHub repository created November 17. [Development history and milestones](docs/BLACK_ENGINE_HISTORY.md) · [Historical 288-commit ledger (pinned Dec 22 snapshot)](docs/BLACK_ENGINE_COMMIT_LEDGER_2026-12-22.md).

**Asset interchange:** [Batch 8](docs/BLACK_ASSET_INTERCHANGE_BATCH_08.md) integrates GPU-resident eight-influence skeletal/morph geometry into native Scene PBR lighting and shadows, adds FBX textured rigs and blendshapes, scoped glTF mesh quantization, and OBJ/MTL normal maps/mirrored tangents. [Batch 7](docs/BLACK_ASSET_INTERCHANGE_BATCH_07.md) supplies animation states and root motion. [Batch 9 acceptance plan](docs/BLACK_ASSET_INTERCHANGE_BATCH_09_PLAN.md) | [98-entry asset roadmap](docs/BLACK_ASSET_PIPELINE_ROADMAP.md). Complete cooked/editor/runtime, unsupported render modes, format coverage and physical Linux GPU remain open.

**Research spotlight:** [AI Creator research](wiki/AI-Creator-Research.md) · [Five benchmark cases](docs/research/AI_CREATOR_BENCHMARK_PROTOCOL.md) · [Implementation status](docs/CURRENT_STATUS.md).

**V1 research:** [engine lessons from Unreal 5.9](docs/research/UNREAL_59_ENGINE_LESSONS_2026-12-21.md) · [video workflow review](docs/research/UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md) · [proposed release gates](docs/BLACK_ENGINE_V1_RELEASE_GATES.md).

**Asset runtime Batch 9:** 11 self-contained cooked assets, static GLB/glTF/FBX/OBJ/MTL and animated skeletal/morph playback on native Windows Vulkan and D3D12 (CPU/GPU), plus Linux CPU runtime. [Scope and 46/46 package checks](docs/BLACK_ASSET_INTERCHANGE_BATCH_09.md) | [Native capture comparison](docs/media/animation-batch9-package-proof.jpg). Full-format/engine-wide production readiness remains open.

**Essential native import milestone: COMPLETE** (.glb, .gltf, .fbx, .obj, .mtl; supported profile only). [Completion record](docs/BLACK_ASSET_PIPELINE_ROADMAP.md#essential-native-import-milestone-complete-2026-12-22).

**Asset runtime Batch 10:** native glTF source curves, versioned cooked assets, real Fox character, mixed rigid/skin FBX, bone key and numeric weight editing, 32-actor PBR qualification, static-CRT offline release package. [Batch 10 status and qualification](docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md). Full-format, engine-wide and physical Linux GPU gates remain open.

## What it can do

| Area | What's in the source |
| --- | --- |
| **Black-Mesh** | Clustered static virtual geometry, streamed geometry pages, GPU-driven culling and indirect drawing. [Scope and measurements](docs/BLACK_ENGINE_BEP003_GEOMETRY_BENCHMARK.md) |
| **Black-Horizon** | Sun and sky atmosphere, HDR rendering, clustered lighting and shadows. The [Project Horizon sky preset](docs/PROJECT_HORIZON_CUMULUS_SKY.md) is a configurable baked backdrop, not a live volumetric weather system. |
| **2D and physics** | CPU sprite and tile rendering, fixed-step simulation, replays and experimental box collision. The independent [3D Crate Lab](docs/3d/crate_lab.md) compares Jolt and Bullet on small fixtures. |
| **Platforms** | Windows is the native graphics target. Linux supports CPU/headless tests and separate software Vulkan platform probes; the production native Linux GPU renderer is unsupported in this preview. Browser (WebGL 1/2, WebGPU) is an **experimental RHI sample preview**, not a qualified native renderer; legacy backends also have narrower scope. [Platform guide](docs/PLATFORM_BUILD.md) · [Known limitations](docs/KNOWN_FAILURES.md) |

## Project Horizon gallery

A look around the mountain base. Select an image for full size, or open the [complete gallery](docs/PROJECT_HORIZON_GALLERY.md) for all 12 captures.

| Wide valley | Pines and cumulus |
| --- | --- |
| [![The outpost at the bottom of a pine-studded valley.](docs/media/project-horizon/valley.jpg)](docs/media/project-horizon/valley.jpg) | [![A low view through pine branches toward the mast and cloud bank.](docs/media/project-horizon/cumulus.jpg)](docs/media/project-horizon/cumulus.jpg) |

| Rooftop solar | Operations room |
| --- | --- |
| [![A high angle on the roof-mounted solar panels and the surrounding slope.](docs/media/project-horizon/roof.jpg)](docs/media/project-horizon/roof.jpg) | [![The wide operations floor with windows, wall display, and workstations.](docs/media/project-horizon/operations.jpg)](docs/media/project-horizon/operations.jpg) |

| Crew quarters | Equipment storage |
| --- | --- |
| [![Bunks and a window looking onto the pines.](docs/media/project-horizon/crew.jpg)](docs/media/project-horizon/crew.jpg) | [![Lockers, shelves, and supply cases in the utility room.](docs/media/project-horizon/storage.jpg)](docs/media/project-horizon/storage.jpg) |

## Build from source

On Windows, install **Visual Studio with Desktop development with C++**, the **Windows SDK**, **CMake 3.25+**, and **Vulkan SDK headers**. Open an x64 Developer PowerShell and run:

```powershell
git clone https://github.com/kiacoder/black-engine.git
cd black-engine
cmake -S . -B build
cmake --build build --config Release --target black_engine horizon_baked_sky_contract_tests --parallel 3
ctest --test-dir build -C Release -R "^horizon_baked_sky_contract$" --output-on-failure --no-tests=error
```

The command assumes a Visual Studio multi-config generator. If Vulkan headers aren't found, rerun configuration with `-DBLACK_ENGINE_VULKAN_HEADERS=C:/path/to/include`. See the [platform guide](docs/PLATFORM_BUILD.md) for Linux CPU builds and alternative setup. The full Project Horizon mountain-base scene needs its [complete world asset bundle](docs/PROJECT_HORIZON_CUMULUS_SKY.md). Use the Project Horizon source launcher after building and supplying these assets; the build/test commands alone do not install the mountain-base world.

## Documentation

| If you want to… | Start here |
| --- | --- |
| Learn the graphics fundamentals | [Graphics workshop](wiki/Learn.md) |
| Build, run or tune a preview | [Platform build guide](docs/PLATFORM_BUILD.md) · [Project Horizon](docs/PROJECT_HORIZON_CUMULUS_SKY.md) |
| Integrate with engine APIs and rendering | [RHI contract](docs/RHI_CONTRACT.md) · [Frame graph](docs/FRAME_GRAPH_CONTRACT.md) · [2D physics](docs/2d/physics2d.md) |
| Understand design decisions and evidence | [Research in practice](docs/RESEARCH_TO_PRACTICE.md) · [Research library](research/README.md) · [Benchmarks](docs/benchmarks/README.md) |
| See what works today or what is planned | [Current status](docs/CURRENT_STATUS.md) · [Roadmap](docs/BLACK_ENGINE_MASTER_ROADMAP.md) |

## Repository size

The historical engine-only snapshot `f69dedf` contained **1,137,621 physical lines of tracked text** in **2,057 text files**, including **249,863 nonblank lines of source** and **27,006 lines of Markdown documentation**. Source includes tests, samples, tooling and comments. The then-tracked generated shader headers accounted for **786,134 physical lines**, so this was a **historical repository size**, not a million lines of handwritten code.

The native shader storage now avoids tracking the 226 duplicate Vulkan word-array headers and compacts offline D3D12 bytecode. The underlying binary modules and shader features remain intact; current line counts are lower because build artifacts are materialized as needed. [Full breakdown and reproducible counting command](docs/REPOSITORY_SIZE.md) and [repository storage policy](docs/REPOSITORY_STORAGE_POLICY.md).

## Help, contributing and license

Use [GitHub Discussions](https://github.com/kiacoder/black-engine/discussions) for questions and [Issues](https://github.com/kiacoder/black-engine/issues) for reproducible bugs. Include the commit or release, OS, GPU/driver, backend and steps to reproduce. See [Contributing](.github/CONTRIBUTING.md) and report sensitive findings through the [security policy](.github/SECURITY.md).

Original engine software is released under the [0BSD license](LICENSE). See [licensing scope](docs/LICENSING.md) for third-party materials and branding.

## Scene interchange geometry cache Batch 1 (2026-12-22)

BAP-F004 OpenUSD (.usd/.usda/.usdc/.usdz) has a working explicit pinned SDK bridge, F005 Blender (.blend) a trusted-local pinned Blender GLB-to-native cook bridge, and F006 Alembic (.abc) a working optional native C++ Ogawa SDK importer including changing topology. Shared .bgcache exact authored sample/previous-sample hold runtime, source-free Windows and Linux CPU packages; actual native Windows Vulkan and D3D12 ordinary PBR captures. Windows 18/18 fresh-package entry checks and Linux 5/5 passed locally. Full-format, Linux host Blender, native Linux graphical and production isolation/large streaming gates remain open; the three roadmap rows stay unchecked. [Technical evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_01.md).

## Scene interchange Batch 2 (2026-12-22)

Batch 2 verified confined USD layer composition and multi-member layer-only USDZ; packed PBR and multi-object/mixed rigid+skin Blender conversion; native Alembic concave planar polygon/animated face-set partitions and one-open sequential cooking; explicit topology-compatible cache interpolation. Windows and WSL 36/36 selected engine regressions each, Windows 26/26 and Linux CPU 7/7 fresh-package checks; native Windows Vulkan/D3D12 proofs. All three format production rows remain open: rich source semantics, Linux authoring/graphics, isolation, large streaming and final CI gates. [Batch 2 detailed evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_02.md). [Production acceptance matrix](docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## Scene interchange Batch 3 (2026-12-22)

Batch 3 verifies bounded USD PreviewSurface PBR textures and layer+image USDZ bundles, eager local payloads with authored offset clocks, independent public and actual Blender-exported sources, and native material oracle. Windows/WSL 36/36 engine regressions each; Windows 39/39 and Linux CPU 10/10 fresh-package checks; USD versus independent glTF native rendered images differ only one RGB intensity in 11/614400 pixels. BAP-F004 remains open for broader semantics, editor, SDK/native route and security; .blend/Alembic rows remain open. [Batch 3 report](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_03.md). [Production acceptance matrix](docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## Scene interchange Batch 4 (2026-12-22)

[Native Blender import comparison](docs/media/scene-interchange-batch4-proof.jpg) | [Machine-readable evidence](docs/media/scene-interchange-batch4-results.json). Local suites: 36/36 native and 16/16 portable tests plus 28 actual Blender checks per OS; 57/57 Windows and 15/15 Linux CPU fresh-package checks. Next: Alembic schema/time/streaming.

Batch 4 qualifies the exact Blender 5.2.2 host on both Windows and WSL Linux, explicitly opted-in seekable Zstd source containers, bounded evaluated Mirror/Array/Triangulate geometry and independently animated rig palettes. It retains source-free native playback and exact Blender/engine validation. BAP-F005 remains open for broader semantics, version matrix, dependency isolation and editor/reimport qualification. [Detailed Batch 4 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_04.md).

## Blender 5.3 stable qualification (2026-12-22)

Blender 5.3.0 stable (build 02f0899d78e3) and existing pinned 5.2.2 LTS now have verified Windows and WSL source-to-cooked mesh/rig/PBR/modifier profiles. Explicit backward support: 5.2.45 source on 5.3.0. 5.3.31 source on 5.2.2 refuses; no silent downgrade. All eight real 5.3 sources yield byte-identical native assets across OS. Other versions, pointcloud/Gaussian splats, arbitrary modifiers, NLA, shapes and hostile-file processing remain open. [Release and test evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BLENDER_53.md).

## Scene interchange Batch 5 (2026-12-22)

[Native visibility capture comparison](docs/media/scene-interchange-batch5-proof.jpg) | [Exact memory and runtime receipt ledger](docs/media/scene-interchange-batch5-results.json). Next: production isolation and hardening (Batch 6).

Batch 5 verifies native Alembic animated inherited visibility and independent property clocks, explicit v2 mixed empty/visible frames, bounded disk-range streaming with single encoded-frame cache, actual Blender 5.3 issued-archive numeric oracle, and source-free Windows Vulkan/D3D12 and WSL CPU. In a 64 MiB archive peak process memory fell about 89.6% Windows/82.4% Linux with identical eager playback. Fresh package 73/73 Windows and 23/23 Linux CPU. Blender hidden-frame export timing discrepancy is documented, not silently corrected. All three production rows remain open. [Detailed Batch 5 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_05.md).

## Scene interchange Batch 6 (2026-12-22)

Batch 6 adds bounded worker launch/cancellation, strict Linux isolation for self-contained USD and native Alembic, explicitly refused unsupported strict routes, upgraded Pillow 13.0.0, libjpeg-turbo 3.2.2 and Alembic 1.8.13, malformed-file and exact cooked replay verification. Blender 5.2.2/5.3.0 remains verified in trusted authoring mode; actual strict Blender background startup is not qualified. The Windows worker is not an OS filesystem/network sandbox. All three production rows stay open for security/platform, semantic coverage, reimport and final release gates. [Batch 6 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_06.md).

## Scene interchange Batch 7 (2026-12-23)

Batch 7 adds the editor-facing scene asset registry with stable UUID, content-addressed cooked revisions, source/dependency/tool provenance, stale detection, bounded transactional reimport and rollback, cooperative cancellation and revision-bound character overlay namespaces. Twelve unit checks and seven real workflow scenarios per Windows/WSL passed, including strict-positive WSL USDZ/Alembic and intentional Windows strict refusals. Native Vulkan editor handoff restored all three original images bit-for-bit after source removal. All three format production rows remain open for full final qualification, broader semantics, host security, complete GUI and physical Linux graphics. [Batch 7 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_07.md).

## Scene interchange Batch 8 (2026-12-23)

Batch 8 final planned qualification verifies an independently authored Blender DCC workload (36 parts, 33,152 triangles) through all six source extensions, three repeat cooks per OS, exact cross-platform asset hashes, exact 36 per-authored-path USD mesh/material payloads, strict WSL closed USDZ/native ABC, and 19-asset fresh packages (86/86 Windows, 28/28 WSL Linux CPU). Six public USD cases include four intentional unsupported refusals; two genuine upstream Alembic HDF5 archives refuse. Bounded trusted workflows are qualified, but all three production rows remain open because broader semantics, full host isolation, GUI, p99/physical Linux GPU and exact-revision hosted gates remain. Do not equate finishing planned batches with full production ready. [Batch 8 qualification](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_08.md).

## Scene interchange Batch 9 (2026-12-23)

Batch 9 adds explicit USD Skel classicLinear animation baking through pinned 26.11 SDK into native source-free geometry caches. Genuine RiggedSimple (50 authored poses) and RiggedFigure (2 authored, 31 resampled poses) pass independent position/normal oracles on Windows and WSL including strict Linux with exact cooked hashes; two-root local composition, source-free registry rollback and actual native Vulkan/D3D12 render verified. Default unsupported rig refusal remains. This is a baked animation lane, not native editable USD joints or arbitrary UsdSkel. Full production rows stay open. [Batch 9 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_09.md).

## Scene interchange Batch 10 (2026-12-23)

Batch 10 implements a separate explicit OpenUSD native editable classicLinear rig route through the pinned SDK into GLB joint hierarchy/TRS/4-8 influence skinning and native .bchar. Genuine public rigs, Z-up centimeters, eight influences and independent palettes pass native deformation oracles on Windows and WSL bounded/strict; actual Vulkan/D3D12 GPU skinning and Win32 bone/weight editing, save/reopen, registry reimport/rollback pass. Native blended-affine normal policy intentionally differs from SDK-weighted normals and is documented; physical Linux GPU, broad source semantics, strict Windows and full editor/release qualification remain open. Blender/Alembic scope is unchanged; BAP-F004/F005/F006 remain unchecked. [Batch 10 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_10.md).

## Scene interchange Batch 11 (2026-12-23)

Batch 11 closes the bounded editable USD source-normal convention gap with weighted individual joint inverse transposes in C++ CPU, Vulkan/D3D12 compute and resident PBR, serialized in backward-compatible .bchar v3; ordinary assets still write v2. Native dense/sparse UsdSkel blend shapes and animated weights are retained, independently checked against the actual USD SDK across six cases and 214 time evaluations per Windows/WSL route. 36/36 selected CPU regressions each OS; 12 native render runs and both Win32 inspector paths pass. Full source semantics, strict Windows, physical Linux graphics and release gates remain open; Blender/Alembic scope unchanged. BAP-F004/F005/F006 remain unchecked. [Batch 11 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_11.md).

## Scene interchange Batch 12 (2026-12-23)

Batch 12 qualifies mapped USD mesh-local palettes, reordered sparse animation joints with rest fallback, corrective inbetween native morph tracks, and actual USD binary16 scale interpolation in .bchar v4 (v1-v3 readers remain compatible). Real 20-joint/19-mesh-joint/4-animated-joint and six-morph test; 239 time evaluations per Windows/WSL route, 36/36 selected CPU regressions each OS and 12 real native render runs plus both Win32 inspector proofs. Source logical shape editing, broader USD/Blender/Alembic semantics and platform/security/release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 12 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_12.md).

## Scene interchange Batch 13 (2026-12-23)

Batch 13 qualifies native OpenUSD morph-only assets without a synthetic source skeleton, and mixed skeletal, morph and rigid animation in one cooked scene. Canonical independently sampled translation, orientation and scale tracks retain parent-child hierarchy; dense, sparse and corrective in-between morphs use the native runtime. Three independent routes evaluated 435 source/runtime sample times, Windows and WSL CPU suites passed 36/36 each, and 18 physical Windows GPU/CPU render runs plus four actual inspector edit/reset/undo proofs passed. All F004-F006 production gates remain open; no full specification or physical Linux GPU claim. [Batch 13 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_13.md).

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

### Sensei environment workflow: implementation research (2026-12-23)

[Source audit and Black Engine transfer plan](docs/research/SENSEI_ENVIRONMENT_WORKFLOW_AUDIT_2026-12-23.md) records the pinned workflow, reference/camera/object-mask comparisons, scoped transactions, geometry and material gates, bounded review loops, editable kit contracts and future benchmark acceptance criteria. These are research targets, not shipped features; scene-interchange qualification remains independent. No external generation was run.

## Scene interchange Batch 14 (2026-12-23)

Batch 14 preserves original named USD logical morph drivers and nonzero primary/in-between knots in GLB metadata and backward-readable .bchar v5. Native Win32 inspector edits one logical scalar, resolves the correct signed adjacent knot coefficients, leaves other drivers unchanged, and verifies exact edit/clear/Undo pixel restoration on Vulkan and Direct3D 12. Three Windows/WSL routes passed 63 independent edit comparisons (maximum error 4.68428e-7), 435 original animation samples and registry checks; four native GPU editor runs passed. Older v2/v4 assets reopened; ordinary glTF/FBX direct morph edits unchanged. This supersedes the logical-overlay gap in Batch 13; cross-node/partition synchronization, source curve reauthoring, mapped baked/native parity, broader format semantics, strict Windows, physical Linux hardware GPU and clean release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 14 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_14.md).

## Scene interchange Batch 15 (2026-12-23)

Batch 15 extends the explicit baked USD route to reordered sparse joint mappings, dense/sparse morph targets, signed corrective inbetweens, morph-only and mixed animated scenes. Shared SDK shape validation and original authored knot-event timing preserve parity. Windows trusted and WSL strict each pass 91 baked samples across five independent fixtures, 5 explicit-time snapshots, 5 source-free caches and all five byte-identical cross-platform cache hashes; maximum native/baked position difference 2.93031e-06 m. Four physical Windows GPU cache-render runs yield 12 distinct temporal checkpoints. This closes bounded mapped baked/native parity, not full production qualification. Cross-partition synchronized editor changes, broader source semantics, strict Windows, physical Linux graphics and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 15 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_15.md).

## Scene interchange Batch 16 (2026-12-23)

Batch 16 retains one native GLB node/mesh and logical weights channel per actual USD morph source mesh across multiple material primitives, not one override per subset. Source path groups preserve separate materials, skin/rigid binding and independent same-name drivers. Windows and strict WSL each pass 55 native pose checks, 14 signed edits, 31 baked/native checks and 212 shared source seam vertices with zero printed positional gaps; both cases have byte-identical GLB/character/cache packages across platforms. Four actual Vulkan/D3D12 resident GPU edit/reset/Undo proofs pass with visible changes in all three material colors. This closes bounded partition synchronization, not full production readiness. General transform/shader/composition, source authoring, host security, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 16 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_16.md).

## Scene interchange Batch 17 (2026-12-23)

Batch 17 preserves bounded USD rigid/morph animated xform stacks through native exact operation chains: animated paired pivots, vector/axis TRS, orient inverses, all six Euler orders and multi-turn rotation subdivision, static affine shear and reset hierarchy inheritance. Windows and strict WSL each pass 1664 independent source/native matrix comparisons, 104 native pose checks, 14 logical edits and 32 baked/native samples, with max matrix scalar error 9.2194e-07; both GLB/character/cache outputs byte-identical. Eight physical Windows Vulkan/D3D12 readback and resident editor runs pass, max CPU/GPU component difference 1.19209e-07; six prior fixtures per OS preserve exact artifact hashes. Animated skinned ancestry and nonrepresentable animated matrix/inverse scale remain outside the bounded native lane, and full production gates stay open. BAP-F004/F005/F006 remain unchecked. [Batch 17 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_17.md).

## Scene interchange Batch 18 (2026-12-23)

Batch 18 qualifies animated USD skeleton-root ancestry and nonidentity geometry bind in the bounded classicLinear native lane: skeleton world moves once, reset and shared carrier preserve independent palettes, mapped sparse/eight-weight rig animation, constant-influence mesh, linked material morphs and rigid siblings. Windows and strict WSL each pass 7540 source/native joint/world matrix comparisons, 298 native pose samples, 21 logical edits, 142 baked/native checks and 194880 exact cache-to-baked-GLB triangle corners. All three native GLB/character outputs match across OSes; two baked cache hashes differ but exhaustive decoded max position difference is 2.63418e-09 m with exact topology/materials. Twelve real Vulkan/D3D12 GPU runs pass with maximum CPU/GPU component difference 2.38419e-07. This closes bounded moving skeletal ancestry, not full production readiness. Inherited binding, face-varying normals, DQS, source semantics, strict Windows, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 18 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_18.md).

## Scene interchange Batch 19 (2026-12-23)

Batch 19 qualifies inherited USD classicLinear skeleton/animation relationships and authored face-varying normals, including indexed normal primvars, shared-point hard edges, sparse mapped palettes, nonidentity skin bind, signed logical morph changes, and reversed winding. Across Windows and strict WSL, 112 native pose samples, 24 edits, 114,240 native triangle corners, 64 baked samples and 53,760 exact decoded cache/GLB corners pass; 48 transactional rejection cases. Eight actual native Vulkan/D3D12 runs pass (max CPU/GPU component error 2.38419e-07). Direct and inherited binding GLBs match; native cross-platform bytes match. This closes the bounded relationship and hard-normal gate, not universal format support; broader skin/animation inheritance, DQS, independent corpus, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 19 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_19.md).

## Scene interchange Batch 20 (2026-12-23)

Batch 20 qualifies inherited USD classicLinear joint palettes, indices, weights, affine geometry binds and skinning method, including split providers, shared constant influence rows, local overrides, preserved hard-edge normals and mapped eight-weight rigs. Windows and strict WSL pass 40 inherited owner checks, 1528 authored point influence rows, 112 native pose samples, 24 edits, 116,688 native triangle corners, 64 baked samples and 54,912 exact decoded cache/GLB corners. 80 transactional rejection cases and eight actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07); direct-to-inherited registry reimport retains cooked hash and overlay but records distinct source revisions, failed reimport retains active, rollback plays source-free. This closes the bounded skin attribute gate, not universal format support; indexed influences, DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 20 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_20.md).

## Scene interchange Batch 21 (2026-12-23)

Batch 21 qualifies indexed USD classicLinear joint-index/weight row primvars and inherited morph-only animation, including independent inherited tables, shared constant influences, mixed indexed/unindexed streams, nearest override and independent logical morph controls. Windows and strict WSL pass 28 indexed attribute accesses, 3718 authored row indices, 12 morph-only animation target checks, 246 native pose samples, 108 edits, 241,848 native corners, 150 baked samples and 102,744 exact decoded cache/GLB corners. 116 transactional rejection cases and sixteen actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07). Direct/expanded-to-indexed/inherited registry reimport retains cooked hash/overlay while recording distinct source revisions; invalid index reimport and source-free rollback pass. This closes the bounded indexed influence/morph-only gate, not universal format support; DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 21 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_21.md).

## Scene interchange Batch 22 (2026-12-23)

Batch 22 qualifies native rigid DQS (CPU, actual Vulkan/D3D12 GPU plus resident PBR) and explicit positive-affine SDK DQS baked caches, with per-mesh policy and version-6 cooked assets; prior LBS bytes preserved. Deterministic heaviest-joint hemisphere sign masks resolve near-180-degree GPU precision ambiguity. Across Windows and strict WSL 102 native poses, 12 signed edits, 8,208 native corners and 6,048 exact cache/GLB corners pass; 24 malformed inputs reject. Six native and four baked GPU rendering runs pass; max CPU/GPU component error 2.68221e-07. Cross-platform numeric equivalence verified rather than byte identity. Native nonrigid DQS and broader production gates still open; use explicit SDK bake for nonrigid DQS. [Batch 22 evidence](docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_22.md).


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
