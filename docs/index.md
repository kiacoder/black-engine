---
layout: default
title: "Black Engine — Experimental Real-Time Engine"
description: "Project Horizon mountain-base showcase, rendered in the experimental Black Engine C++23 renderer with Windows Vulkan/D3D12 graphics."
---

# Black Engine

## Project Horizon: mountain-base preview

[![A mountain outpost beneath the cumulus sky, backed by a steep pine-studded ridge.](media/project-horizon/ridgeline.jpg)](PROJECT_HORIZON_GALLERY.md)

Black Engine is an independent C++23 real-time engine and renderer. The featured Project Horizon scene is a playable mountain outpost, with exterior terrain, pines, rooftop equipment, and furnished interiors. The images below are actual 1080p in-engine captures of the v63 mountain base from December 20, 2026 (Windows Vulkan), separate from the new Windows executable qualification.

**[Download Project Horizon for Windows x64](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/black-engine-project-horizon-mountain-base-windows-x64.zip)** · [Verify checksum](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/SHA256SUMS-Project-Horizon-20261225.txt) · [Release notes](https://github.com/kiacoder/black-engine/releases/tag/project-horizon-mountain-base-dev-20261225)

[Explore the gallery](PROJECT_HORIZON_GALLERY.md) · [Download the original renders](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/Project-Horizon-Mountain-Base-Renders-20261225.zip) · [Run the preview](PROJECT_HORIZON_CUMULUS_SKY.md) · [Build the engine](PLATFORM_BUILD.md)

| Wide mountain valley | Operations room |
| --- | --- |
| [![Station at the bottom of the mountain valley.](media/project-horizon/valley.jpg)](media/project-horizon/valley.jpg) | [![Furnished operations room and workstations.](media/project-horizon/operations.jpg)](media/project-horizon/operations.jpg) |

### Mountain-base gallery montage

<video controls preload="metadata" poster="media/project-horizon/ridgeline.jpg" style="max-width:100%;height:auto" width="640">
  <source src="media/project-horizon/mountain-base-gallery.mp4" type="video/mp4">
</video>

[Watch/download the 27-second silent montage (720p MP4)](media/project-horizon/mountain-base-gallery.mp4). It presents the 12 actual rendered stills in sequence, not live gameplay footage.

**Available now:** the December 25 Windows development prerelease is a 201 MB complete ZIP with the engine, world and sky. Verify the checksum, extract everything, then open Black-Engine-Project-Horizon.exe or Play Project Horizon.cmd. The package passed exact file/hash verification and CPU-only asset preflight; the latest executable was not freshly GPU-tested. [Verification scope](PUBLIC_PREVIEW.md#availability-and-verification). This source landing page is not evidence that GitHub Pages is live.

## Engine and engineering

Black-Mesh provides researched static virtual geometry facilities (cluster LOD, streaming and GPU-driven culling/draws). Black-Horizon develops lighting, atmosphere, HDR and PBR. The [cumulus backdrop](PROJECT_HORIZON_CUMULUS_SKY.md) is a configurable baked sky, not a live volumetric weather system. Windows Vulkan and D3D12 are the primary native targets; other platform and browser targets have explicitly narrower scope.

[Project repository](https://github.com/kiacoder/black-engine) · [Current implementation status](CURRENT_STATUS.md) · [Known limitations](KNOWN_FAILURES.md) · [Documentation](README.md) · [Research](../research/README.md) · [License scope](LICENSING.md)

Earlier landing drafts, historical BVG/race-test numbers and older renderer experiments are preserved in the [dated source snapshot](https://github.com/kiacoder/black-engine/blob/a2af25b79cce34372d7e154c6d7e79774d31fb46/docs/index.md). For current claims follow the status and evidence documents. There is no public performance/superiority claim or broad production-readiness claim.
