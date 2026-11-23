---
layout: default
title: "Black Engine — Black-Mesh Virtualized Geometry"
description: "Black Engine is a C++23 real-time rendering project building Black-Mesh, a GPU-driven virtualized-geometry system for dense static meshes on D3D12 and Vulkan."
---

# Black Engine

**2026-11-23 authoritative checkpoint:** [REPOSITORY_CHECKPOINT_2026-11-23.md](REPOSITORY_CHECKPOINT_2026-11-23.md) is the current private-development resume point.

**2026-11-22 status:** Black-Mesh v1 static virtualized-geometry scope is accepted. Black-Horizon v1 is active through **H3.4 / BH-040 sky-view + physical Sun background** on native D3D12/Vulkan. The classic material path and scene-owned Sun remain accepted; atmosphere now includes validated Rayleigh/Mie/ozone physics, **256x64** transmittance, **32x32** multiple scattering, a **192x108 RGBA16F** sky-view transfer LUT, and a physical HDR sky/Sun background composite with CPU/GPU agreement. Full Debug/Release acceptance is **67/67 enabled passed** in each configuration (68 registered). Renderer/FrameGraph atmosphere integration, aerial perspective, filtered IBL, shadows and AO/indirect GI remain roadmap work. This is a private development snapshot, not a public release. See [H3 evidence](BLACK_HORIZON_H3.md), [H1.0G](BLACK_HORIZON_H1_0G.md), [project checkpoint](REPOSITORY_CHECKPOINT_2026-11-21.md) and [Horizon One scope](BLACK_HORIZON_V1_SCOPE_CHARTER.md).

**Black Engine** is an independent C++23 real-time rendering project. Its current flagship subsystem, **Black-Mesh**, is a GPU-driven virtualized-geometry pipeline for dense static meshes.

> This landing page is prepared for a future public launch. The repository and Pages site should remain private/disabled until publication is explicitly approved.

## Black-Mesh today

Black-Mesh currently combines deterministic clustering, QEM-based hierarchical representations, conservative geometric-error estimation, mixed-LOD seam repair, GPU-resident hierarchy traversal, compacted-frontier selection, GPU culling and indirect drawing.

The modern path is hardware-tested on **Direct3D 12** and **Vulkan**. Current work also includes multi-view refinement, material-aware simplification boundaries, optional normal/tangent/UV/material sidecars and shared immutable atlas payloads.

**Current verified state:** Black-Mesh v1 **100% of the defined static virtual-geometry acceptance scope**; this does not imply Nanite superiority, editor completeness, or the completion of future CPU-GPU optimization work. Earlier ~70% estimates are historical checkpoints.

## What still has to ship

Production completion still requires larger topology/asset coverage, HZB occlusion, visibility/material resolve,
deterministic external import/preprocess tooling,
asynchronous page I/O/decompression/upload/prefetch/GPU-residency/eviction, production memory budgets, 10M+ triangle acceptance scenes and
reproducible equivalent-quality competitor comparisons. Deterministic whole-cluster page layout, bounded CPU page residency, validated BSX v2 page-topology persistence and
independently addressable page geometry payloads with exact file ranges are already implemented.

No Nanite parity or superiority claim is currently made.

## Scope

Black-Mesh 1.0 targets **static meshes**. Foliage and tree-specific rendering/LOD policies are intentionally deferred.

## Technical keywords

C++23 · virtualized geometry · GPU-driven rendering · level of detail · mesh simplification · D3D12 · Vulkan · indirect rendering · real-time rendering

For engineering details, see [Current status](CURRENT_STATUS.md), [Known gaps](KNOWN_FAILURES.md), [Active checkpoint](NEXT.md) and the repository [README](../README.md).

### 70% raw page-buffer decode checkpoint

Black-Mesh page decoding is now independent of mapped-file lifetime. `DecodeBlackMeshPagePayload(std::span<const std::uint8_t>, ...)` validates and reconstructs one logical page from caller-owned bytes using alignment-independent copies, while `LoadBlackMeshPagePayload` is only the mapped-BSX adapter. Tests prove exact page-range copying, mapped/raw equivalence, successful decode after the file mapping closes, and transactional rejection of truncated or corrupted raw buffers. Actual random-access file reads, asynchronous scheduling, residency integration, GPU staging/upload, prefetch and production eviction remain open.
