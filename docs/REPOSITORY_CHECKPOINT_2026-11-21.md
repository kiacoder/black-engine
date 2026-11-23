# Black Engine — Private Source and Research Checkpoint

> **Superseded for continuation:** use [REPOSITORY_CHECKPOINT_2026-11-23.md](REPOSITORY_CHECKPOINT_2026-11-23.md) for the current pushed snapshot. This file is retained as dated historical evidence.

**Date:** 2026-11-21
**Hardware:** THINKCOCO, Windows 11, RTX 4060 Laptop GPU, Intel Core i9-14900HX
**Branch:** `main` · **Remote:** `origin` (`kiacoder/black-engine`)
**Publishing:** private development snapshot. Commit/push permission is separate from public visibility, Pages, licensing, or asset-distribution permission.

This is the current engineering summary. Read actual Git state with `git log -1` and `git status -sb`; the active Horizon work remains local above checkpoint `5703dda` unless a later Git operation explicitly changes that.

## 1. Accepted Black-Mesh v1 static-geometry scope

Black-Mesh v1 / 1.x static virtual geometry meets its defined acceptance scope: deterministic clustering, QEM/recursive spatial hierarchy and LOD, BSX v2 preprocessed assets and random-access page payloads, asynchronous streaming, bounded CPU/GPU residency, HZB-backed visibility, GPU indirect drawing, source geometry sidecars (normal/tangent/UV0/material IDs), and testable renderer integration. See [CURRENT_STATUS.md](CURRENT_STATUS.md) and [research/BLACK_MESH_FINDINGS.md](../research/BLACK_MESH_FINDINGS.md) for exact boundaries.

The separate post-v1 CPU-GPU optimization track retains its last recorded **18%** status after BM-CPU-05. That is a dated engineering estimate, not the completion percentage of the accepted Black-Mesh v1 scope.

**Not demonstrated:** Nanite parity/superiority, production-perfect arbitrary animation/foliage/deformation, universal importers, or automatic 60 FPS in every 10-million-triangle scene.

## 2. Black-Horizon v1 — Horizon One

**Product charter:** [BLACK_HORIZON_V1_SCOPE_CHARTER.md](BLACK_HORIZON_V1_SCOPE_CHARTER.md)
**Engineering roadmap:** [BLACK_HORIZON_V1_ROADMAP.md](BLACK_HORIZON_V1_ROADMAP.md)
**Research synthesis:** [research 21](../research/21-black-horizon-v1-lighting-foundations.md)

Black-Horizon v1 is active development, not a finished lighting release. As of the 2026-11-22 continuation above this dated checkpoint, the verified path extends from the H0 graphics/HDR resource foundation through **H3.4 / BH-040 sky-view + physical Sun background**. See [H3](BLACK_HORIZON_H3.md) for the current atmosphere state and [H1.0G](BLACK_HORIZON_H1_0G.md) for the Scene Sun foundation; the table below preserves the original checkpoint lineage.

### Verified native D3D12/Vulkan foundation

| Milestone | Verified capability | Evidence |
| --- | --- | --- |
| BH-001 | CPU/GPU GGX directional-light/material prototype, normals and normal matrices | [BH-001](BLACK_HORIZON_BH001.md) |
| H0.1A–C.3 | sampled Texture2D resources, immutable descriptor snapshots, logical graphics bindings, multi-texture + UBO layouts | [H0.1C.3](BLACK_HORIZON_H0_1C_3.md) |
| H0.2A–C.3A | RGBA16F HDR targets, Cube faces/mips, CPU Cube upload, equirectangular conversion, Radiance RGBE file ingress | [H0.2C](BLACK_HORIZON_H0_2C.md) |
| H0.2C.3B.1/.2 | real HDR scene/tone-map graph and joint Texture2D + Cube + UBO graphics layout | [HDR scene](BLACK_HORIZON_H0_2C_3B_1.md) · [mixed resources](BLACK_HORIZON_H0_2C_3B_2.md) |
| H1.0A | view-dependent textured Cook–Torrance GGX direct-light shader with CPU/GPU oracle cases | [H1.0A](BLACK_HORIZON_H1_0A.md) |
| **H1.0B.1–B.6** | UV0, hardware sRGB, immutable MaterialAsset, native RGBA8 upload/cache/scene submission, independent Repeat/Clamp U/V samplers, deterministic full Texture2D mip chains | [H1.0B](BLACK_HORIZON_H1_0B.md) |
| **H1.0C.1–C.3** | strict GLB geometry/material ingress, embedded PNG decode, sRGB base color, packed linear metallic/roughness maps, independent base/MR samplers and four-resource PBR submission | [H1.0C](BLACK_HORIZON_H1_0C.md) |
| **H1.0D.1–D.3** | authored tangents, linear normalTexture + signed scale, reflection-correct tangent-space PBR shading and vector-aware normal-map mip generation/upload | [H1.0D](BLACK_HORIZON_H1_0D.md) |
| **H1.0E.1–E.2** | core glTF emissiveFactor + sRGB emissiveTexture, stable 256-byte factor ABI, bounded five-/six-resource emissive submission | [H1.0E](BLACK_HORIZON_H1_0E.md) |

Current exact hardware evidence on **both D3D12 and Vulkan** includes:
- varying UV centroid **(129,132,86)**;
- real scene MaterialAsset output **(105,52,44)**;
- Repeat/Repeat material output **(96,162,61)**;
- address probes CC **(255,255,0)**, RC **(0,0,255)**, CR **(0,255,0)**, RR **(255,0,0)**;
- explicit uploaded Texture2D LOD1 **(17,203,91)**;
- exact RGBA8_UNORM and RGBA8_SRGB upload/copyback.

H1.0B.6 material mip generation filters RGB in linear light, re-encodes sRGB, keeps alpha linear, and area-filters odd dimensions. CPU regressions distinguish correct sRGB downsampling (~188 for black/white) from encoded-space averaging (~128).

### Not yet a Black-Horizon v1 release

Still open: anisotropic texture filtering quality; alpha mask/blend and double-sided material/raster completeness; AO/occlusion for the future indirect term; broader glTF image/primitive support; physically filtered diffuse/specular IBL; procedural sky/atmosphere and coherent sun; real shadows; production exposure/color management; bounded GI; editor authoring; and full classic/Black-Mesh shading parity.

The temporary zero-weight black Cube in the current direct material path is a typed-layout placeholder, **not IBL**.

## 3. Build/test evidence

- Machine: THINKCOCO (Windows, NVIDIA RTX 4060 Laptop GPU)
- Configuration: CMake multi-config Debug and Release
- Fresh full **Debug and Release builds succeeded** through H1.0E.2. Full-tree Debug earlier exposed repeatable MSVC C1041 compiler-PDB write collisions across independent targets; global MSVC `/FS` synchronizes PDB writes. D3D12 RHI CTest dGPU/iGPU entries now launch through `${CMAKE_COMMAND} -E env`, which preserves real child exit codes while avoiding the observed CTest-only late Windows teardown exception.
- Current registry: **67 tests**, **66 enabled**, one deliberately disabled `rhi_vulkan_igpu`; disabled is not counted as pass.
- Monolithic CTest now passes **66/66 enabled** tests in both Debug and Release.
- Vulkan HDR and material acceptance are separate processes (`renderer_hdr_scene_vulkan` and `renderer_hdr_material_vulkan`), removing the prior second-device teardown/reinitialization harness failure.
- H1.0E exact evidence is recorded in [BLACK_HORIZON_H1_0E.md](BLACK_HORIZON_H1_0E.md): factor-only emissive `(73,127,170)`, textured emissive `(127,0,173)` and normal+emissive `(133,0,175)` on both D3D12/Vulkan. H1.0D normal evidence remains identity `(22,0,23)`, reflected-X `(0,0,0)` and generated normal LOD1 `(180,180,231)`. Build products remain local artifacts.
- This acceptance does not prove photorealism, every GPU/driver, Nanite parity, or complete Horizon One v1.

## 4. Active next engineering gate

**Alpha mask/blend and double-sided material/raster policy**:
1. preserve base-color alpha through immutable material ownership and shader sampling;
2. import core glTF `alphaMode` OPAQUE/MASK/BLEND and finite `alphaCutoff`;
3. implement MASK discard/coverage deterministically and BLEND with explicit native blend state;
4. implement double-sided culling plus correct back-face normal/tangent orientation;
5. prove native D3D12/Vulkan coverage, blending and back-face behavior without changing opaque C/D/E pixels.

After that: AO + filtered IBL, sky/sun, shadows, and Black-Mesh material parity.

## 5. Source-of-truth hierarchy

1. Source code, actual GPU readbacks and test logs.
2. [RHI contract](RHI_CONTRACT.md), [Frame Graph contract](FRAME_GRAPH_CONTRACT.md), and actual capabilities.
3. [CURRENT_STATUS.md](CURRENT_STATUS.md), [H1.0E](BLACK_HORIZON_H1_0E.md), and this checkpoint.
4. [Horizon scope charter](BLACK_HORIZON_V1_SCOPE_CHARTER.md), [BACKEND_OPEN_TASKS.md](BACKEND_OPEN_TASKS.md), [NEXT.md](NEXT.md).
5. Dated research and milestone records, whose historical observations do not automatically equal the latest state.

**Git practice:** do not reset, clean, commit, push, change visibility, enable Pages, select a public license, or publish assets unless explicitly authorized. Keep build logs, credentials and machine-specific markers out of source commits.
