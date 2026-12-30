# Black Engine Repository Checkpoint — 2026-11-23

> **Historical snapshot.** The next task and test counts below were recorded on November 23. Use [current status](CURRENT_STATUS.md) and [next work](NEXT.md) for continuation.

**Branch:** `main`
**Purpose:** end-of-session preservation checkpoint before commit/push.
**Scope:** whole repository, with Black-Mesh v1 and Black-Horizon/Horizon One state summarized for safe continuation.

## Executive state

Black-Mesh remains on the **v1 / 1.x** product line. Its accepted static virtualized-geometry scope remains intact; the post-v1 optimization backlog is still separate work.

Black-Horizon / Horizon One is accepted through **H3.4 / BH-040 sky-view + physical HDR Sun background** as standalone CPU/native-RHI foundations on D3D12 and Vulkan.

Accepted Horizon chain:

1. H0 resource/HDR/FrameGraph/RHI foundations.
2. H1 classic glTF/PBR material path:
   - UV0 + hardware sRGB;
   - immutable MaterialAsset;
   - PNG + strict GLB ingress;
   - packed metallic/roughness;
   - tangent-space normal mapping + vector-aware normal mips;
   - emissive factor/texture;
   - OPAQUE/MASK/BLEND;
   - single-/double-sided raster policy;
   - bounded transparent ordering/depth behavior.
3. H2 / H1.0G Scene Sun:
   - validated scene-owned Sun/LightingEnvironment;
   - isolated lighting revision;
   - shared three-slot Scene-light UBO at binding 9;
   - Sun edits do not rebuild geometry or rewrite material UBOs.
4. H3.1 atmosphere physics:
   - SI-unit Earth-like planet/Rayleigh/Mie/ozone model;
   - density profiles, planet occlusion, ray boundaries;
   - independent CPU transmittance oracle.
5. H3.2 transmittance LUT:
   - 256x64 RGBA16F;
   - 64 integration samples;
   - max native CPU/GPU error **0.000477672**.
6. H3.3 approximate multiple scattering:
   - 32x32 RGBA16F;
   - actual H3.2 transmittance texture dependency;
   - 64 Fibonacci-sphere directions, 20 samples/ray;
   - geometric-series `Psi_ms = L2/(1-f_ms)`;
   - max native CPU/GPU error **4.25056e-05**.
7. H3.4 sky-view + visible physical Sun:
   - 192x108 RGBA16F sky-view transfer LUT;
   - native D3D12 error **0.000120185**;
   - native Vulkan error **0.0000951141**;
   - physical HDR sky background and Sun disk sourced from the same Scene Sun;
   - max background relative error about **0.00159 D3D12 / 0.00199 Vulkan**.

The standalone atmosphere chain is therefore numerically proven, but **not yet owned/scheduled by the real Renderer/FrameGraph**.

## Exact next task

**Renderer/FrameGraph atmosphere integration.**

Do not start a new disconnected lighting model. The next implementation should:

- give Renderer ownership/cache lifetime for the accepted H3.2/H3.3/H3.4 resources;
- invalidate static/dynamic atmosphere resources from Scene Sun + atmosphere revisions;
- schedule transmittance -> multiple scattering -> sky-view -> HDR sky background through the real FrameGraph;
- render the physical sky behind scene geometry;
- preserve the accepted CPU/native-RHI oracles.

After that:

1. atmospheric transmittance applied to direct Scene Sun on scene surfaces;
2. aerial-perspective 3D/froxel LUT and scene-color integration;
3. H4/BH-050 filtered diffuse/specular sky/HDRI IBL;
4. shadows, AO/indirect lighting and later GI/material parity.

AO must affect the future indirect/ambient term, not direct sunlight.

## Verification at wrap-up

CTest registry:

- **68 registered**;
- **67 enabled**;
- one deliberately disabled entry: `rhi_vulkan_igpu`.

Builds on the exact wrap-up tree:

- Debug serial `ALL_BUILD`: **PASS**;
- Release serial `ALL_BUILD`: **PASS**.

Final test coverage was run split because the Windows CTest driver again exhibited the already-documented D3D12 wrapper/harness hang after starting `rhi_d3d12` even though the child process was no longer active.

Debug:

- isolated `rhi_d3d12` + `rhi_d3d12_igpu`: **2/2 PASS**;
- all remaining registry entries: **65 enabled PASS**, 1 disabled;
- total enabled coverage: **67/67 PASS**.

Release:

- isolated `rhi_d3d12` + `rhi_d3d12_igpu`: **2/2 PASS**;
- all remaining registry entries: **65 enabled PASS**, 1 disabled;
- total enabled coverage: **67/67 PASS**.

This is a harness/process-lifetime issue, not an atmosphere assertion failure. Do not disable the D3D12 iGPU test or add sleeps to hide it.

`git diff --check` reports no whitespace errors; only Windows LF/CRLF conversion warnings.

## Important numerical references

H3.1 CPU transmittance:

- sea-level zenith: **(0.940386, 0.867648, 0.762348)**;
- sea-level horizon: **(0.106425, 0.00957919, 0.0000520654)**;
- 30 km zenith: **(0.996748, 0.991219, 0.993512)**.

H3.3 CPU multiple scattering:

- noon-ish low altitude: **(0.0229069, 0.0295838, 0.0444007)**;
- below-horizon Sun: **(0,0,0)**;
- high altitude: **(0.0159172, 0.017339, 0.0252357)**.

H3.4 CPU sky references:

- day zenith: **(0.00408812, 0.00890027, 0.0213492)**;
- dusk zenith: **(0.0000321652, 0.0000204126, 0.0000518285)**;
- toward-Sun horizon: **(0.118321, 0.111899, 0.0943109)**;
- anti-Sun horizon: **(0.0708962, 0.0827167, 0.0815878)**.

## Repository hygiene

Local verification/build folders matching `/build_*/` are ignored and must not be committed.

Source, generated shader/SPIR-V headers, tests, docs and research notes are part of the snapshot.

No repository visibility change is authorized by this checkpoint.

## Continuation reading order

1. `docs/REPOSITORY_CHECKPOINT_2026-11-23.md` — this file.
2. `docs/CURRENT_STATUS.md`.
3. `docs/NEXT.md`.
4. `docs/AI_HANDOFF.md`.
5. `docs/BLACK_HORIZON_H3.md`.
6. `docs/BLACK_HORIZON_V1_SCOPE_CHARTER.md`.
7. `docs/BLACK_HORIZON_V1_ROADMAP.md`.
8. `docs/RHI_CONTRACT.md` and `docs/FRAME_GRAPH_CONTRACT.md`.
9. `docs/BACKEND_OPEN_TASKS.md` for the parallel Black-Mesh backlog.
10. `research/21-black-horizon-v1-lighting-foundations.md`.

This checkpoint is the authoritative handoff for the next session.
