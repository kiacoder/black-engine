---
layout: default
title: "Black Engine — Experimental Real-Time Engine"
description: "Public development preview of an independent C++23 game engine and renderer with Black-Mesh static virtual geometry, D3D12/Vulkan and experimental Black-Horizon lighting."
---

# Black Engine

## Current local graphics demo (2026-12-20)

The playable Project Horizon mountain demo shares its cumulus sky with Stayborough v0.17. Neither local review build is a public release. This landing page is not a new download or deployment announcement.

[Project Horizon cumulus guide](PROJECT_HORIZON_CUMULUS_SKY.md) · [Stayborough integration](STAYBOROUGH_INTEGRATION.md)

The repository is public. Read the [public preview guide](PUBLIC_PREVIEW.md) or view the [project and screenshots](https://github.com/kiacoder/black-engine). This file is a landing-page draft; it is not evidence that GitHub Pages is live.
## Current BVG checkpoint (2026-12-08)

**Current-scene diagnostic: 60/68 original, 61/71 expanded.** This landing page is a draft. The linked report is engineering evidence, not a public performance claim. [Current evidence and gate ledger](BVG_CURRENT_EVIDENCE.md).


## Current reconciliation — 2026-11-29

Unpublished landing draft. Project Horizon v0.23 demonstrates native 1080p Vulkan/D3D12 rendering, textured landscape, PBR architecture, persistent clipmap shadows and authored foliage. Experimental engine, no release or performance superiority claim. [Current status](CURRENT_STATUS.md) · [Demo findings](PROJECT_HORIZON_FINDINGS.md).

---

## Historical material (retained; not current status)

**Historical landing-page draft — reconciled 2026-11-23.** This is not evidence of a public release, open-source license, or finished engine.

Black Engine builds first-party real-time rendering and geometry systems. The accepted **Black-Mesh v1/1.x static-geometry milestone** includes source clustering, LOD hierarchy, BSX v2 persistence, bounded CPU/GPU page residency, D3D12/Vulkan streamed indirect drawing and conservative HZB occlusion. Its internal shared-static fixture represents **10,485,760 effective triangles**, not 10M unique triangles or an equivalent-quality Nanite comparison.

## Active lighting research: Black-Horizon

Native HDR sky/Sun H3.4 and H3.5A surface Sun attenuation are tested; H3.5B.1 provides a bounded opt-in aerial preview. **H3.6A.1** adds experimental sky-background fog and procedural clouds. **The user rejected the current cloud/fog appearance**; this is not physically realistic scene-wide fog, cloud self-shadowing, modular weather or finished GI.

A layered, interchangeable fog/cloud system is an **approved architecture goal**: versioned Scene weather, FogModel, CloudDensityProvider, CloudLightingProvider, physical HDR depth composition and cross-API capability tiers. The provider architecture itself **has not been implemented**. [Modular weather ADR](BLACK_HORIZON_MODULAR_WEATHER_ARCHITECTURE.md).

## QA and honesty boundary

Black-Lab contains 12 core and 10 research **bounded first-slice** modules. Current CTest registry has **81 entries (80 enabled, one disabled)**. The Release main 78 enabled and isolated NVIDIA D3D12 tests passed; the Intel D3D12 test failed at teardown on first attempt and passed on retry. This is **not a clean first-attempt full pass**. [Current status](CURRENT_STATUS.md) / [Known failures](KNOWN_FAILURES.md).

No public performance/superiority claim or uncalibrated high-resolution FPS claim is made.

## Engineering navigation

[Current implementation](CURRENT_STATUS.md) · [Open issues](KNOWN_FAILURES.md) · [Modular weather design](BLACK_HORIZON_MODULAR_WEATHER_ARCHITECTURE.md) · [Horizon roadmap](BLACK_HORIZON_V1_ROADMAP.md) · [Active priorities](NEXT.md) · [Project README](../README.md).

**Publishing, licensing, pushing and GitHub Pages activation require separate approval.**
