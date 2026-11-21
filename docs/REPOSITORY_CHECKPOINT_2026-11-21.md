# Black Engine — Private Source and Research Checkpoint

**Date:** 2026-11-21
**Hardware:** THINKCOCO, Windows 11, RTX 4060 Laptop GPU, Intel Core i9-14900HX
**Branch:** `main` · **Remote:** `origin` (`kiacoder/black-engine`)
**Publishing:** GitHub repository verified **PRIVATE** via `gh repo view` during this checkpoint. Permission to push **does not** authorize changing repo visibility, enabling GitHub Pages or selecting a public license.

This is a **current engineering status summary**, not a self-referential record of the eventual Git commit SHA. Read actual commit/push state with `git log -1` and `git status -sb`.

## 1. Accepted Black-Mesh v1 static-geometry scope

Black-Mesh v1 / 1.x static virtual geometry meets its **defined acceptance scope**: deterministic clustering, QEM/recursive spatial hierarchy and LOD, BSX v2 preprocessed assets and random-access page payloads, asynchronous streaming, bounded CPU/GPU residency, HZB-backed visibility, GPU indirect drawing, source geometry sidecars (normal/tangent/UV0/material IDs), and testable renderer integration. See [CURRENT_STATUS.md](CURRENT_STATUS.md) and [research/BLACK_MESH_FINDINGS.md](../research/BLACK_MESH_FINDINGS.md) for exact boundaries.

The separate *post-v1 CPU-GPU optimization* track has its own last recorded status of **18%** after BM-CPU-05. That is a dated engineering estimate, **not** the completion percentage of the accepted Black-Mesh v1 scope. It must not be updated without comparable measurement evidence.

**Not demonstrated:** Nanite parity/superiority, production-perfect arbitrary animation/foliage/deformation, universal importers, or automatic 60 FPS in every 10-million-triangle scene.

## 2. Black-Horizon v1: Horizon One

**Product charter:** [BLACK_HORIZON_V1_SCOPE_CHARTER.md](BLACK_HORIZON_V1_SCOPE_CHARTER.md)
**Engineering roadmap:** [BLACK_HORIZON_V1_ROADMAP.md](BLACK_HORIZON_V1_ROADMAP.md)
**Research synthesis:** [research 21](../research/21-black-horizon-v1-lighting-foundations.md)

Black-Horizon v1 is an **active development effort**, not complete. Its release goal is authorable outdoor and indoor PBR lighting: sun, atmospheric sky, skylight diffuse/specular IBL, actual shadows, HDR exposure/tone mapping, bounded indirect bounce lighting, and compatible lighting/shadow participation for classic and Black-Mesh virtualized geometry.

### Verified H0 resource infrastructure (2026-11-21)

| Milestone | Verified capability | Evidence |
| --- | --- | --- |
| BH-001 | CPU/GPU GGX direction-light/material prototype, normals, normal matrices and opt-in classic mesh preview | [BH-001 research and tests](BLACK_HORIZON_BH001.md) |
| H0.1A | D3D12 RGBA8 sampled graphics texture (render-to-texture -> shader read -> GPU pixel readback) | [H0.1A](BLACK_HORIZON_H0_1A.md) |
| H0.1B | Vulkan sampled combined image/sampler descriptor sets, per-draw snapshots and in-flight resource lifetime | [H0.1B](BLACK_HORIZON_H0_1B.md) |
| H0.1C.1 | D3D12 1,024-slot per-command-ring descriptor pages, 1,040-bind page-rollover stress test and distinct same-frame pixels | [H0.1C.1](BLACK_HORIZON_H0_1C_1.md) |
| H0.1C.2 | Versioned resource-binding declaration: logical binding 3 maps to HLSL t3/s3 and Vulkan set=0,binding=3; native GPU readback **20,217,33** on both backends | [H0.1C.2](BLACK_HORIZON_H0_1C_2.md) |

**Precisely what H0.1C.2 supports:** one fragment-stage sampled RGBA8 Texture2D bound through a declared resource-layout version. Future binding kinds are reserved in the data type but **not implemented** yet. Unsupported backends fail closed.

**Next active task — H0.1C.3:** simultaneous multi-resource graphics bindings (two sampled 2D textures plus at least one frame/light uniform buffer), complete-binding validation, per-draw immutable descriptor snapshots, and D3D12/Vulkan pixel verification. Then H0.2 HDR targets and sampled cubemaps, sky/IBL infrastructure.

### Not yet a Black-Horizon v1 release

No physically based Sky Atmosphere rendering pass, integrated sun/sky lighting, real IBL, shadow maps, skybox/cubemap asset path, general HDR render pipeline, probe GI, editor lighting authoring, or full Black-Mesh shader parity is complete. The old sphere studio and reflection-card shader are diagnostic placeholders, not a rendering-quality acceptance.

## 3. Build/test evidence

- Machine: THINKCOCO (Windows, NVIDIA RTX 4060 Laptop GPU)
- Configuration: CMake multi-config Debug and Release
- **Full Debug build** succeeded; CTest: **57 passed / 57 enabled / 58 registered / 1 disabled (Vulkan iGPU) / 0 failed**.
- **Full Release build** succeeded; same **57/57 enabled passing**, one disabled test, no enabled failures.
- Focused native RHI GPU tests showed matching `H0.1C.2 binding=3 GPU pixel: 20,217,33` on D3D12 and Vulkan.
- Exact logs: `build/h0-1c2-full-Debug-build.log`, `build/h0-1c2-full-Debug-ctest.log`, `build/h0-1c2-full-Release-build.log`, `build/h0-1c2-full-Release-ctest.log`. These are local `build/` products and intentionally **not committed**.
- Disabled Vulkan iGPU test is **not counted as passing**.
- Historical Black-Mesh 51-test and early BH 55-test snapshots in milestone journals remain valid for their historical date only; current cross-subsystem total is 57 enabled.
- These tests do not demonstrate visual parity, photorealism, throughput parity with Nanite, or stable operation on every driver and GPU.

## 4. Research updates and provenance

- New [21 — Horizon One lighting research](../research/21-black-horizon-v1-lighting-foundations.md) ties published atmosphere, GGX/IBL, cascaded shadows, D3D12/Vulkan descriptors and probe GI to the actual milestones.
- The research index and all curated original Markdown research studies now include a **dated current-status pointer**; their prior measurements, hypotheses, author and source chronology are preserved.
- Existing PDF/JSON research archives, source-extracted materials, and untrusted reference pages are preserved as archival evidence; they were **not regenerated, redated or represented as newly verified**.
- Developer docs, status/handoff/roadmap, RHI/Frame Graph limitations and publishing guidance are linked or reconciled to this checkpoint.

## 5. Next engineering and release risk register

- **H0.1C.3:** multi-sampled textures + descriptor-backed per-light/frame data; error on missing resources, lifetime and race validation.
- **H0.2:** HDR image capabilities, cube/array/mipmap and depth-comparison sampling, basic tonemapping pipeline and frame-graph lifetime tests.
- **BH atmosphere/lighting:** sun-derived sky LUTs, skylight irradiance and GGX prefiltered IBL, real shadows, view-correct PBR, and bounded probe GI.
- **Black-Mesh integration:** preserve virtual-page residency and LOD ownership; shader/material, caster visibility and in-flight streaming parity are future v1 release gates.
- **Backend honesty:** native D3D12 and Vulkan lead; reduced/legacy backends must explicitly reject unsupported resources.
- **Performance:** quality tiers and benchmarks must measure active frames (not idle on-demand FPS), GPU pass costs and comparative baselines.
- **Security and publishing:** private source backup/commit is separate from approval to publish publicly. Do not add licensing/asset distribution claims without verification.

## 6. Source-of-truth hierarchy

1. Source code, actual GPU readbacks and test logs.
2. [RHI contract](RHI_CONTRACT.md), [Frame Graph contract](FRAME_GRAPH_CONTRACT.md) and actual capabilities.
3. [CURRENT_STATUS.md](CURRENT_STATUS.md) and this dated checkpoint.
4. [Horizon scope charter](BLACK_HORIZON_V1_SCOPE_CHARTER.md), [BACKEND_OPEN_TASKS.md](BACKEND_OPEN_TASKS.md), [NEXT.md](NEXT.md).
5. Dated research and milestone records, whose historical observations do not automatically equal the latest state.

**Git practice:** stage all intended source/asset/docs files, scan for secrets and oversized/nonredistributable accidental files, run `git diff --cached --check`, confirm a private remote, then commit and push. Keep build logs, credentials and machine-specific markers ignored. The actual final commit SHA and push result are observed from Git, not predicted by this document.
