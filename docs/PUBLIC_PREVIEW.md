# Black Engine public development preview

## Current source versus released preview (2026-12-25)

The final source repair checkpoint [f8fb86a](https://github.com/kiacoder/black-engine/commit/f8fb86afa3c197a488843c3e8e46faa9ade8b6d8) now includes a minimal native Windows Scene Editor (F2) and verified native accessibility. The published package on this page is still the earlier d234696 development release, with its own immutable hash and CPU-only extracted preflight; it does not contain later editor changes. [Full engineering retrospective](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md).

## Featured scene: Project Horizon mountain base

[![Project Horizon station under the cumulus sky and mountain ridge.](media/project-horizon/ridgeline.jpg)](PROJECT_HORIZON_GALLERY.md)

Black Engine is an independently developed C++23 game engine and real-time renderer. The source repository became public on 2026-12-08. It is an experimental preview, not a production release. The original software is available under [0BSD](../LICENSE). See [licensing scope](LICENSING.md).

Project Horizon is the featured playable mountain-base scene. The gallery contains actual Windows Vulkan 1080p captures of the v63 mountain base taken on December 20, 2026, from the documented local preview. The imagery shows the outpost, pine-studded valley, rooftops, operations room and living quarters.

- [Explore the complete 12-image mountain-base gallery](PROJECT_HORIZON_GALLERY.md).
- [Watch the 27-second silent gallery montage](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/mountain-base-gallery.mp4), assembled from those same rendered stills, not live gameplay footage; [download all 12 original full-resolution renders](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/Project-Horizon-Mountain-Base-Renders-20261225.zip).
- **[Download the complete Project Horizon Windows x64 ZIP](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/black-engine-project-horizon-mountain-base-windows-x64.zip)** ([checksums](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/SHA256SUMS-Project-Horizon-20261225.txt), [release notes](https://github.com/kiacoder/black-engine/releases/tag/project-horizon-mountain-base-dev-20261225)).
- [Run and customize Project Horizon](PROJECT_HORIZON_CUMULUS_SKY.md).
- [Build the engine from source](PLATFORM_BUILD.md).
- Learn with the [Kiacoder Graphics & Rendering Wiki](../wiki/README.md), from computer basics to graphics research.
- Browse the [implementation status](CURRENT_STATUS.md), [known limitations](KNOWN_FAILURES.md), [roadmap](BLACK_ENGINE_MASTER_ROADMAP.md), [research library](../research/README.md), and [publishing checklist](PUBLISHING.md).
- For a reproducible engine bug, use [GitHub Issues](https://github.com/kiacoder/black-engine/issues). For setup questions or project feedback, use [GitHub Discussions](https://github.com/kiacoder/black-engine/discussions). Do not use either for sensitive security reports; see the [security policy](../.github/SECURITY.md).

## Availability and verification

**Published prerelease:** [Project Horizon - Mountain Base, December 25, 2026](https://github.com/kiacoder/black-engine/releases/tag/project-horizon-mountain-base-dev-20261225). The full Windows x64 package includes the engine, 151 scene entities, 104 GLB models, sky resources, launcher, file inventory and notices. No separate scene download is needed. The public source checkout alone still does not contain the full world.

1. Download the [ZIP](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/black-engine-project-horizon-mountain-base-windows-x64.zip) and [SHA-256 checksum file](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/SHA256SUMS-Project-Horizon-20261225.txt); run Get-FileHash with SHA256 on the downloaded ZIP and compare the result.
2. Extract the entire ZIP into a normal folder. Double-click **Black-Engine-Project-Horizon.exe** or **Play Project Horizon.cmd**.
3. Windows 10/11 x64 and a compatible Vulkan driver (default) or Direct3D 12-capable GPU are required. WASD moves, Shift sprints, Space jumps, hold right mouse button to look, R resets. The launcher accepts d3d12. Close the window to exit.

### Exact release evidence

| Check | Evidence |
| --- | --- |
| Source and hosted build | [d234696](https://github.com/kiacoder/black-engine/commit/d2346963df99c9194fd434f176dd6c90cd1e3df3); [Windows build and executable provenance](https://github.com/kiacoder/black-engine/actions/runs/51809414715) succeeded; all 17 hosted CI jobs passed for the source checkpoint. |
| Engine executable SHA-256 | bdb33e503bff7aef02fc711e7f13a28306390c3982dd0a1da50b340fee8bee2e |
| Complete ZIP identity | 201,440,726 bytes; SHA-256 eb8b98000feee23718b8a2394f3ad0b02e53be07257825bc9f19f2f2b6359e59; 120 verified members. |
| Assembled package preflight | Exact ZIP membership/hashes verified; extracted executable completed --verify-horizon-assets with exit 0 without opening a graphics device. |
| Published asset integrity | GitHub release server digests verified against the package, gallery video, original renders ZIP, cover image and downloaded checksum manifest. |

The cryptographically verified GitHub build attestation covers the native **engine executable only**, not the assembled world ZIP. It is not Windows Authenticode or a trusted publisher code-signing certificate. Use approved security procedures; do not disable OS protections. The ZIP is independently checksummed. The newly packaged executable was not run on the GPU during release preparation; the prior [Project Horizon findings](PROJECT_HORIZON_FINDINGS.md) and gallery depict actual earlier v63 Windows Vulkan captures, not fresh qualification of this executable. This is a development prerelease, not production hardware qualification.

The owner authorized redistribution of the included world assets. Known source attribution and native third-party notices are in the package; the engine's 0BSD license does not automatically apply to all world assets. Historical Windows prereleases are retired and are not the current download. [Version policy](VERSION_POLICY.md).

Use the [Windows CMake build guide](PLATFORM_BUILD.md) for a source build, with the complete world assets available locally for the scene. The primary native graphics targets are Vulkan and Direct3D 12. Other backends have narrower capabilities; see the [RHI contract](RHI_CONTRACT.md).

## Research and reuse

Original project notes are available in the [research library](../research/README.md). Cited papers, slides, screenshots and other third-party material remain subject to their own terms; repository visibility is not a license grant. Where available, cite or link to the original publisher.
