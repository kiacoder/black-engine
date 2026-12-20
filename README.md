# Black Engine

<img src="design/logos/logo-1-black-cube.png" alt="Black Engine cube logo" width="100">

An independent **C++23 game engine and real-time renderer** for experimenting with GPU-driven geometry, physically based lighting, and game physics. The native renderer targets **Vulkan and Direct3D 12 on Windows x64**. Black Engine is a development preview, not a production-ready engine.

[Try the demo](#try-the-demo) · [Build from source](#build-from-source) · [Documentation](docs/README.md) · [Graphics wiki](wiki/README.md) · [0BSD](LICENSE)

![Black Engine coding time on Hackatime](https://hackatime.hackclub.com/api/v1/badge/U0CSVH31RRS/repo/kiacoder/black-engine)

![Project Horizon mountain outpost surrounded by trees and mountain terrain](docs/media/project-horizon-exterior.jpg)

*Project Horizon, a Black Engine development scene separate from the Alpine Pass download.*

## Try the demo

**[Download Alpine Pass for Windows x64](https://github.com/kiacoder/black-engine/releases/download/alpine-pass-dev2-20261208/black-engine-alpine-pass-windows-x64.zip)** · [Video capture](https://github.com/kiacoder/black-engine/releases/download/alpine-pass-dev2-20261208/alpine-pass-demo.mp4) · [Release notes and checksum](https://github.com/kiacoder/black-engine/releases/tag/alpine-pass-dev2-20261208)

Extract the ZIP and open **Black-Engine-Alpine-Pass.exe**. Press **Space** to pause or resume the camera tour and **Esc** to exit. You need Windows 10 or 11 x64 and a Direct3D 12-capable GPU. The preview is unsigned. No editor or separate asset pack is required. See the [Alpine Pass guide](docs/ALPINE_PASS.md) for troubleshooting.

[See a screenshot from the Alpine Pass download](docs/media/alpine-pass-preview.jpg).

## What it can do

| Area | What's in the source |
| --- | --- |
| **Black-Mesh** | Clustered static virtual geometry, streamed geometry pages, GPU-driven culling and indirect drawing. [Scope and measurements](docs/BLACK_ENGINE_BEP003_GEOMETRY_BENCHMARK.md) |
| **Black-Horizon** | Sun and sky atmosphere, HDR rendering, clustered lighting and shadows. The [Project Horizon sky preset](docs/PROJECT_HORIZON_CUMULUS_SKY.md) is a configurable baked backdrop, not a live volumetric weather system. |
| **2D and physics** | CPU sprite and tile rendering, fixed-step simulation, replays and experimental box collision. The independent [3D Crate Lab](docs/3d/crate_lab.md) compares Jolt and Bullet on small fixtures. |
| **Platforms** | Windows is the native graphics target. Linux has CPU tests and separate Vulkan platform probes, not a qualified full renderer. Browser and legacy backends have narrower scope. [Platform guide](docs/PLATFORM_BUILD.md) · [Known limitations](docs/KNOWN_FAILURES.md) |

## Build from source

On Windows, install **Visual Studio with Desktop development with C++**, the **Windows SDK**, **CMake 3.25+**, and **Vulkan SDK headers**. Open an x64 Developer PowerShell and run:

```powershell
git clone https://github.com/kiacoder/black-engine.git
cd black-engine
cmake -S . -B build
cmake --build build --config Release --target black_engine horizon_baked_sky_contract_tests --parallel 3
ctest --test-dir build -C Release -R "^horizon_baked_sky_contract$" --output-on-failure --no-tests=error
```

The command assumes a Visual Studio multi-config generator. If Vulkan headers aren't found, rerun configuration with `-DBLACK_ENGINE_VULKAN_HEADERS=C:/path/to/include`. See the [platform guide](docs/PLATFORM_BUILD.md) for Linux CPU builds and alternative setup. The full Project Horizon mountain-base scene needs a [separate world asset bundle](docs/PROJECT_HORIZON_CUMULUS_SKY.md); the packaged Alpine Pass demo is the fastest first run.

## Documentation

| If you want to… | Start here |
| --- | --- |
| Learn the graphics fundamentals | [Graphics workshop](wiki/Learn.md) |
| Build, run or tune a preview | [Platform build guide](docs/PLATFORM_BUILD.md) · [Project Horizon](docs/PROJECT_HORIZON_CUMULUS_SKY.md) |
| Integrate with engine APIs and rendering | [RHI contract](docs/RHI_CONTRACT.md) · [Frame graph](docs/FRAME_GRAPH_CONTRACT.md) · [2D physics](docs/2d/physics2d.md) |
| Understand design decisions and evidence | [Research in practice](docs/RESEARCH_TO_PRACTICE.md) · [Research library](research/README.md) · [Benchmarks](docs/benchmarks/README.md) |
| See what works today or what is planned | [Current status](docs/CURRENT_STATUS.md) · [Roadmap](docs/BLACK_ENGINE_MASTER_ROADMAP.md) |

## Repository size

**1,137,621 physical lines of tracked text** in **2,057 text files**, including **249,863 nonblank lines of source** and **27,006 lines of Markdown documentation**. Source includes tests, samples and tooling and counts comments; it excludes the tracked generated shader headers. Those headers alone account for **786,134 physical lines**, so the million-line figure is **repository size**, not a million lines of handwritten code.

Measured on the engine-only source snapshot `f69dedf`. [Full breakdown and reproducible counting command](docs/REPOSITORY_SIZE.md).

## Help, contributing and license

Use [GitHub Discussions](https://github.com/kiacoder/black-engine/discussions) for questions and [Issues](https://github.com/kiacoder/black-engine/issues) for reproducible bugs. Include the commit or release, OS, GPU/driver, backend and steps to reproduce. See [Contributing](.github/CONTRIBUTING.md) and report sensitive findings through the [security policy](.github/SECURITY.md).

Original engine software is released under the [0BSD license](LICENSE). See [licensing scope](docs/LICENSING.md) for third-party materials and branding.
