# Black Engine — C++23 game engine & real-time renderer

**Two roadmaps:** [Black Forge - development tasks](docs/BLACK_FORGE_TASK_ROADMAP.md) and [Bug Towers - audit findings](docs/PUBLIC_ISSUES.md). Keep task progress and bug status separate.

<img src="design/logos/logo-1-black-cube.png" alt="Black Engine open-source C++ game engine cube logo" width="100">

**Build, study and experiment with a native GPU-driven graphics engine.** Black Engine is an independent, open-source C++23 game engine and real-time graphics renderer for Windows, built around **Vulkan and Direct3D 12 (DirectX 12)**. Explore virtualized geometry, physically based rendering (PBR), HDR lighting, atmospheric effects, 2D and physics experiments, and native glTF, GLB, FBX and OBJ asset pipelines.

[Official interactive website](https://kiacoder.github.io/black-engine/) · [All website pages](https://kiacoder.github.io/black-engine/site-map.html) · [Native level editor](https://kiacoder.github.io/black-engine/editor.html) · [Download the playable preview](#download-and-play) · [See the engine in action](#project-horizon-gallery) · [Build from source](#build-from-source) · [Features](#engine-features) · [Documentation](#documentation-and-learning) · [For AI agents and contributors](#for-ai-agents-and-contributors)

**0BSD licensed** · **Development preview 0.1.0** · **Windows x64 native renderer** · **Linux CPU/headless & experimental browser samples** · **No production-readiness claim**

![Black Engine coding time on Hackatime](https://hackatime.hackclub.com/api/v1/badge/U0CSVH31RRS/repo/kiacoder/black-engine)

[![Actual Black Engine Vulkan render of Project Horizon: mountain base beneath a cumulus sky and steep alpine terrain](docs/media/project-horizon/ridgeline.jpg)](docs/PROJECT_HORIZON_GALLERY.md)

*Real Project Horizon v63 capture rendered in Black Engine on Windows Vulkan, December 20, 2026. [Full gallery: 12 original engine captures](docs/PROJECT_HORIZON_GALLERY.md).*

## Black Engine at a glance

| Verified snapshot | Scale or result |
| --- | ---: |
| Project code, shaders, tests and tooling (physical lines) | **346,998** |
| All tracked text, including docs, fixtures, vendor and generated data | **585,738 lines** |
| Markdown documentation and wiki | **702 files / 44,587 lines** |
| Complete tracked source tree, including assets and research | **2,968 files / 125.99 MB** |
| Portable Project Horizon engine executable | **20.50 MB** |
| Playable preview, entire ZIP download | **201.44 MB** |
| Playable preview, extracted files | **201.42 MB** |
| December 25 playable preview contents | **151 entities / 104 GLB models** |
| Source editor Horizon scene | **3,420 authored objects; 3,492 including player rig** |
| Managed V8 shifted-metadata storage fixture | **52.12% smaller than V7** |
| Managed V8 incremental encode fixture | **7.05x faster than full rebuild (merged run)** |
| Merged Windows verification executable | **21,340,672 bytes / 21.34 MB** |
| Merged-source local qualification | **11/11 scoped CTests; native/WARP/asset preflight passed** |
| December audit cycle | **100 of 179 scoped findings fixed** |
| Latest GPU repair qualification | **43/43 native CTests; 10/10 hosted push workflows plus main check** |
| December 25 hosted CI checkpoint (historical) | **10/10 applicable jobs passed** |

*Tracked source measured at [02bc48e](https://github.com/kiacoder/black-engine/tree/02bc48ed8bfcc0b99e207e1935d7f744e74ee4cf) on 30 December 2026; portable release sizes measured 25 December 2026.* These are tracked-tree physical lines (including comments and blanks), **not handwritten LOC** or a performance score. The code subtotal excludes reviewed vendor paths, generated shader headers and asset-fixture text. The 20.50 MB executable alone does not include the demo world. The extracted size is the exact sum of archive member sizes, not OS disk-allocation overhead. [Full measurements and reproducible counting method](docs/REPOSITORY_SIZE.md).

## Download and play

**[Download Project Horizon: Mountain Base — Windows x64, 201.44 MB ZIP](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/black-engine-project-horizon-mountain-base-windows-x64.zip)**

A playable mountain outpost with steep ridges, pine forests, interiors, physically based materials, atmospheric lighting and an authored cumulus backdrop. The portable preview contains the complete world and resources; no installer, asset download or graphics SDK is required.

1. Download the ZIP and [SHA-256 checksum file](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/SHA256SUMS-Project-Horizon-20261225.txt); verify the checksum and extract the entire folder.
2. Double-click `Black-Engine-Project-Horizon.exe` or `Play Project Horizon.cmd`.
3. Use WASD to move, Shift to sprint, Space to jump, right mouse button to look, and R to reset. Close the window to exit.

**Requirements:** Windows 10/11 x64 and a compatible Vulkan driver (default) or Direct3D 12-capable GPU. The launcher accepts `d3d12` as an alternative. Hardware power/VRAM requirements beyond this tested preview have not been comprehensively qualified.

[Release details and attestation](https://github.com/kiacoder/black-engine/releases/tag/project-horizon-mountain-base-dev-20261225) · [27-second silent gallery montage](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/mountain-base-gallery.mp4) · [All original renders](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/Project-Horizon-Mountain-Base-Renders-20261225.zip)

The release was published December 25, 2026. The exact ZIP checksum, executable provenance and extracted CPU-only asset preflight passed. The executable attestation does not cover the whole ZIP and is not Authenticode. The linked gallery depicts genuine earlier v63 Vulkan captures; the exact published executable has **not** been freshly qualified on a GPU. The newer source editor below is not in this earlier release. [Full release verification](docs/PUBLIC_PREVIEW.md#availability-and-verification).

## Engine features

| System | Implemented, tested scope |
| --- | --- |
| **Black-Mesh — virtualized geometry** | Clustered static meshes, geometry pages and streaming, GPU-driven LOD and culling, indirect draws. [Geometry architecture and measurements](docs/BLACK_ENGINE_BEP003_GEOMETRY_BENCHMARK.md) |
| **Black-Horizon — real-time rendering** | Physically based lighting, HDR, clustered lighting, atmosphere, shadows and experimental global illumination. Project Horizon's sky is an authored configurable baked backdrop. [Sky guide](docs/PROJECT_HORIZON_CUMULUS_SKY.md) |
| **Native 3D asset importer** | Supported profiles of GLB/glTF, FBX, OBJ/MTL with materials, rig/morph animation, cooked assets, CPU reference and native Windows GPU playback. [Importer milestone & roadmap](docs/BLACK_ASSET_PIPELINE_ROADMAP.md) |
| **Scene interchange** | Bounded USD/OpenUSD, Blender and Alembic source-to-cooked workflows, cache playback and cross-platform CPU evidence; not full-format conformance. [Production gates](docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md) |
| **Windows native level editor (source build)** | Compact workspace, exact static-mesh picking, volumetric translate/rotate/scale gizmos, hierarchy, multi-selection, undo/redo, searchable assets, optional object tags, viewport modes, portable .beproject files and background save/open/recovery. [Editor guide](docs/BLACK_ENGINE_EDITOR.md) |
| **2D and physics** | CPU sprite and tile rendering, fixed-step simulation, collisions and deterministic replay tooling. Separate [3D Crate Lab](docs/3d/crate_lab.md) uses Jolt/Bullet reference experiments. [2D physics](docs/2d/physics2d.md) |
| **Black Echo — spatial audio** | The portable stereo mixer supports 64 voices, distance attenuation, Doppler, material occlusion, early reflections and room reverb. Scene bindings connect listeners, emitters and acoustic zones. Windows supports live WASAPI playback. Classic mono/stereo integer PCM WAV import is locally qualified; RF64, persistent editor components, HRTF, streaming and non-Windows output remain planned. [Audio guide](wiki/Black-Echo-Audio.md) · [Verification](docs/BLACK_ECHO_AUDIO_ROADMAP.md) |
| **Black Intelligence - optional typed API** | Model-independent, offline-first preview: bounded Scene reads, separate grants, host-approved transforms, creation, material/light/audio controls, optional native editor review/undo, bounded disposable MCP fixtures and an explicitly granted local native-editor connection. [Contract and qualification](docs/BLACK_INTELLIGENCE.md). |
| **Rendering hardware interface (RHI)** | Windows Vulkan and D3D12 as primary backends; narrower D3D9, D3D11 and OpenGL, and experimental browser WebGL 1/2 and WebGPU previews. [RHI contract](docs/RHI_CONTRACT.md) |

### Platform support

| Platform | Status |
| --- | --- |
| Windows x64 Vulkan and Direct3D 12 | **Primary native graphics targets**; real device/framebuffer and CPU regressions. |
| Linux | **CPU/headless and software Vulkan surface probes**; production native physical GPU renderer not qualified. |
| WebGL 1, WebGL 2, WebGPU | **Experimental RHI samples**; both Emscripten 4.0.9 and 7.0.0 compiled; exact local WebGPU artifacts have actual rendering proof. |
| Legacy Direct3D/OpenGL | Reduced-scope compatibility, not equivalent to primary backends. |
| macOS, Android, iOS | Native renderer not qualified or implemented in this preview. |

## Project Horizon gallery

See the real scene in the engine, not promotional concept art. Click an image for full size.

| Wide valley and pines | Rooftop solar |
| --- | --- |
| [![Black Engine terrain and pine-studded mountain valley with an outpost](docs/media/project-horizon/valley.jpg)](docs/media/project-horizon/valley.jpg) | [![Native Vulkan render of rooftop solar panels on a mountain base](docs/media/project-horizon/roof.jpg)](docs/media/project-horizon/roof.jpg) |

| Operations room | Crew quarters |
| --- | --- |
| [![PBR-lit mountain station operations room rendered by Black Engine](docs/media/project-horizon/operations.jpg)](docs/media/project-horizon/operations.jpg) | [![Black Engine interior render of crew quarters overlooking pine trees](docs/media/project-horizon/crew.jpg)](docs/media/project-horizon/crew.jpg) |

[Explore all 12 captures](docs/PROJECT_HORIZON_GALLERY.md).

## Evidence, not hype

Black Engine is a research-oriented independent project with reproducible experiments and documented boundaries. A successful build, a controlled screenshot and production readiness are different things.

- **10,485,760 effective source triangles** in a bounded shared-static workload (32,768 triangles × 320 instances). This is not unique geometry, measured gameplay FPS or a claim of Nanite parity.
- **Native editor proof:** real Vulkan and D3D12 framebuffer changes 2/2; 26/26 NVDA screen-reader labels, independent UI Automation and actual Windows high-contrast keyboard checks. [Accessibility statement](ACCESSIBILITY.md).
- **Browser proof:** valid WASM and both tested SDKs; 8/8 local exact-artifact WebGPU scenarios. Hosted WebGPU GPU steps without adapters were explicitly skipped, not counted as graphics passes.
- **Controlled test evidence:** 18 supported native RHI phases, 2 CLI checks, bounded native recovery and 37,265/37,265 controlled GPU pixel checks. Not arbitrary physical loss/race qualification.
- **Editor project storage:** on a two-scene Horizon CPU fixture, V8 stored 197,392,013 bytes rather than V7’s 412,250,040 bytes. Exact incremental encoding of one metadata edit took 3,220.05 ms versus 22,694.9 ms for a full rebuild in the latest merged-source run (editor open concurrently); 3,986 fragments reused and only three rebuilt. An earlier run measured 1,763.56 ms versus 11,542.5 ms. These are isolated in-memory measurements, not disk throughput or frame FPS. [Measurements and limitations](docs/PUBLIC_BENCHMARKS.md).
- **Transparency:** browse the [public issue register](docs/PUBLIC_ISSUES.md), [Black Engine website and CI dashboard](https://kiacoder.github.io/black-engine/), [known limitations](docs/KNOWN_FAILURES.md), and [December 30 GPU qualification handoff](docs/GPU_QUALIFICATION_HANDOFF_2026-12-30.md). The 100/179 closed audit result was a December 25 checkpoint, not a count of the current issue register.

[Complete 24–25 December engineering retrospective](docs/BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md) · [Current implementation status](docs/CURRENT_STATUS.md) · [Known limitations](docs/KNOWN_FAILURES.md) · [Release gates](docs/BLACK_ENGINE_V1_RELEASE_GATES.md)

## Build from source

On Windows, install Visual Studio with Desktop development with C++, the Windows SDK, CMake 3.25+ and Vulkan SDK headers. In an x64 Developer PowerShell:

```powershell
git clone https://github.com/kiacoder/black-engine.git
cd black-engine
cmake -S . -B build
cmake --build build --config Release --target black_engine horizon_baked_sky_contract_tests --parallel 3
ctest --test-dir build -C Release -R "^horizon_baked_sky_contract$" --output-on-failure --no-tests=error
```

If Vulkan headers are not found, configure with `-DBLACK_ENGINE_VULKAN_HEADERS=C:/path/to/include`. This builds the source, not the complete redistributed Project Horizon world; use the [portable preview](#download-and-play) to play without supplying assets. [Windows, Linux CPU and browser build instructions](docs/PLATFORM_BUILD.md).

In a current Windows source build, press F2 or launch black_engine.exe --editor for the native editor. To open Project Horizon from a checkout with the authorized demo assets, launch run-project-horizon-cumulus.cmd d3d12 --editor. Use File > Save As to create a portable .beproject, Tools > Manage Project Scenes for managed levels, and File > Save Semantic Project As (V8) for opt-in semantic storage. [Detailed controls, file formats and recovery](docs/BLACK_ENGINE_EDITOR.md). `--verify-editor` runs a bounded CPU-only validation probe. The [accessibility regression](tools/verify_scene_editor_accessibility.ps1) checks the real native UI independently.

## Documentation and learning

| Start here | For |
| --- | --- |
| [Documentation map](docs/README.md) | Build, architecture, development and research navigation |
| [Native level editor](docs/BLACK_ENGINE_EDITOR.md) · [Project format wiki](wiki/Native-Level-Editor.md) | Authoring and portable projects |
| [Public issues](docs/PUBLIC_ISSUES.md) · [Benchmarks](docs/PUBLIC_BENCHMARKS.md) · [Website](https://kiacoder.github.io/black-engine/) | Open issues, dated measurements and current hosted verification |
| [Graphics & Rendering Wiki](https://github.com/kiacoder/black-engine/wiki) ([tracked wiki](wiki/README.md)) | Learn computer graphics, rendering algorithms and implementation evidence |
| [Graphics workshop](wiki/Learn.md) | Hands-on graphics fundamentals |
| [Research library](research/README.md) · [Benchmarks](docs/benchmarks/README.md) | Experiments, sources and reproducible methodology |
| [RHI](docs/RHI_CONTRACT.md) · [Frame graph](docs/FRAME_GRAPH_CONTRACT.md) | Native graphics integration |
| [Asset pipeline](docs/BLACK_ASSET_PIPELINE_ROADMAP.md) · [Scene interchange](docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md) | Real import/cook profiles and unresolved gates |
| [Project history](docs/BLACK_ENGINE_HISTORY.md) · [Development roadmap](docs/BLACK_ENGINE_MASTER_ROADMAP.md) | Project decisions, milestones and priorities |

## For AI agents and contributors

The checked-in documentation is the project's navigation and evidence contract. Start with [CURRENT_STATUS](docs/CURRENT_STATUS.md), [NEXT](docs/NEXT.md) and [AI_HANDOFF](docs/AI_HANDOFF.md), then inspect the relevant code and tests. Do not infer backend support from feature names or historical screenshots.

| Directory | What's there |
| --- | --- |
| `engine/` | C++ runtime, renderer/RHI, math, physics, importers, shaders |
| `apps/` | Native Windows and browser sample applications |
| `tests/` | CPU and native graphics regressions, fixtures |
| `tools/` | Build, validation, authoring, diagnostics and repository tools |
| `docs/`, `wiki/`, `research/` | Technical contracts, evidence, educational reference and design work |

Use the [local verification contracts](docs/PLATFORM_BUILD.md), [repository storage policy](docs/REPOSITORY_STORAGE_POLICY.md), and [engineering retrospective](docs/BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md). If a feature or test requires a specific backend, SDK or hardware, report that prerequisite and actual result. Never present a skipped capability as passed.

## Project history, license and contribution

Founded **November 7, 2026**; the first working prototype was documented November 10; the repository was created November 17. The source became public December 8. [Development history](docs/BLACK_ENGINE_HISTORY.md). Version **0.1.0** denotes the engine project, not the separate demo, batch or file-format revisions. [Version policy](docs/VERSION_POLICY.md).

**Original engine code: [0BSD](LICENSE)** — a permissive license for use, modification and redistribution. Third-party dependencies and media have their own applicable terms and attribution; see [licensing](docs/LICENSING.md) and [third-party notices](THIRD_PARTY_NOTICES.md).

[Contribute](.github/CONTRIBUTING.md) · [Ask a question](https://github.com/kiacoder/black-engine/discussions) · [Report a bug](https://github.com/kiacoder/black-engine/issues) · [Private security reporting](.github/SECURITY.md)

*The [long-form previous README](https://github.com/kiacoder/black-engine/blob/22a9f86590bf2f09392f9e06dc79d3fe0f32ef66/README.md) preserves the complete dated interchange-batch archive. This streamlined overview links to the original evidence rather than repeating it.*
