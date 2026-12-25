# Black Engine public development preview

## Featured scene: Project Horizon mountain base

[![Project Horizon station under the cumulus sky and mountain ridge.](media/project-horizon/ridgeline.jpg)](PROJECT_HORIZON_GALLERY.md)

Black Engine is an independently developed C++23 game engine and real-time renderer. The source repository became public on 2026-12-08. It is an experimental preview, not a production release. The original software is available under [0BSD](../LICENSE). See [licensing scope](LICENSING.md).

Project Horizon is the featured playable mountain-base scene. The gallery contains actual Windows Vulkan 1080p captures of the v63 mountain base taken on December 20, 2026, from the documented local preview. The imagery shows the outpost, pine-studded valley, rooftops, operations room and living quarters.

- [Explore the complete 12-image mountain-base gallery](PROJECT_HORIZON_GALLERY.md).
- [Watch the 27-second silent gallery montage](media/project-horizon/mountain-base-gallery.mp4), assembled from those same rendered stills, not live gameplay footage.
- [Run Project Horizon with the local Windows engine and complete world assets](PROJECT_HORIZON_CUMULUS_SKY.md).
- [Build the engine from source](PLATFORM_BUILD.md).
- Learn with the [Kiacoder Graphics & Rendering Wiki](../wiki/README.md), from computer basics to graphics research.
- Browse the [implementation status](CURRENT_STATUS.md), [known limitations](KNOWN_FAILURES.md), [roadmap](BLACK_ENGINE_MASTER_ROADMAP.md), [research library](../research/README.md), and [publishing checklist](PUBLISHING.md).
- For a reproducible engine bug, use [GitHub Issues](https://github.com/kiacoder/black-engine/issues). For setup questions or project feedback, use [GitHub Discussions](https://github.com/kiacoder/black-engine/discussions). Do not use either for sensitive security reports; see the [security policy](../.github/SECURITY.md).

## Availability and verification

The public source checkout has the engine, tests, documentation, research and the Project Horizon baked-sky atlas/profile. It does not contain the entire local mountain-base world bundle. A public self-contained Project Horizon download has not yet been published. Historical Windows prereleases are different snapshots and are not the featured mountain-base demo. The [version policy](VERSION_POLICY.md) separates published tag history from engine and scene revisions.

Use the Windows CMake project and an appropriate C++23 toolchain to build the local executable. Run the [Project Horizon source launcher](../run-project-horizon-cumulus.cmd) after installing the complete world assets in their expected layout. Vulkan and Direct3D 12 are the primary native targets. Other backends have narrower capabilities; see the [RHI contract](RHI_CONTRACT.md). Black-Mesh's accepted milestone covers static virtualized geometry, not feature parity with Nanite. Black-Horizon atmosphere, weather, shadows and indirect lighting remain under development.

No new hardware test or benchmark was performed for this presentation update. Prior native visual evidence is build/scene-specific; see [Project Horizon findings](PROJECT_HORIZON_FINDINGS.md). Gallery pictures are engine-rendered captures from development builds, not a claim about every executable, a fresh release build or production performance.

## Research and reuse

Original project notes are available in the [research library](../research/README.md). Cited papers, slides, screenshots and other third-party material remain subject to their own terms; repository visibility is not a license grant. Where available, cite or link to the original publisher.
