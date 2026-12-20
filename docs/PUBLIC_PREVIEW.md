# Black Engine public development preview

## Local builds are not public downloads (2026-12-20)

Project Horizon cumulus and Stayborough v0.17 are tracked in the local review branch. They are not represented by older public binaries and this is not an announcement of a new release.

[Project Horizon cumulus guide](PROJECT_HORIZON_CUMULUS_SKY.md) · [Stayborough integration](STAYBOROUGH_INTEGRATION.md)

Black Engine is an independently developed C++23 game engine and real-time renderer. The source repository became public on 2026-12-08. It is an experimental preview, not a production release. The original software is available under [0BSD](../LICENSE). See [licensing scope](LICENSING.md).

## Start here

- [Download the Windows Renderer Foundations v4 preview and checksum](https://github.com/kiacoder/black-engine/releases/tag/renderer-foundations-v4-dev-20261201).
- Learn with the [Kiacoder Graphics & Rendering Wiki](../wiki/README.md), from computer basics to graphics research.
- Read the [release scope](BLACK_ENGINE_RENDERER_FOUNDATIONS_V4.md) and [repository README](../README.md).
- Browse the [implementation status](CURRENT_STATUS.md), [known limitations](KNOWN_FAILURES.md), [roadmap](BLACK_ENGINE_MASTER_ROADMAP.md), [research library](../research/README.md), and [publishing checklist](PUBLISHING.md).
- For a reproducible engine bug, use [GitHub Issues](https://github.com/kiacoder/black-engine/issues). For setup questions or project feedback, use [GitHub Discussions](https://github.com/kiacoder/black-engine/discussions). Do not use either for sensitive security reports; see the [security policy](../.github/SECURITY.md).

## What the public snapshot contains

The Renderer Foundations v4 checkpoint covers the engine source, tests, documentation and research. Vulkan and Direct3D 12 are the primary native targets. Other backends have narrower capabilities; see the [RHI contract](RHI_CONTRACT.md). Black-Mesh's accepted milestone covers static virtualized geometry, not feature parity with Nanite. Black-Horizon atmosphere, weather, shadows and indirect lighting remain under development.

The repository does not include the full local demo asset library, build caches, or raw render captures. The Windows ZIP is a prerelease, not an installer or a promise that every demo scene shown in the gallery ships in that ZIP. Gallery pictures are engine-rendered captures from development builds, not a claim about exact v4 output.

## Build and verification

Use the Windows CMake project and an appropriate C++23 toolchain. The existing build and test commands are recorded with their scope in the [worktree build notes](WORKTREE_CHECKPOINT.md). Keep your build directory separate from source. Check whether a particular fixture requires assets not bundled here before treating a missing file as a runtime regression.

No new native test run or benchmark was performed for this documentation update. Historical measurements apply to the build, commands and hardware recorded with them. A GPU pass time is not a game frame time.

## Research and reuse

Original project notes are available in the [research library](../research/README.md). Cited papers, slides, screenshots and other third-party material remain subject to their own terms; repository visibility is not a license grant. Where available, cite or link to the original publisher.
