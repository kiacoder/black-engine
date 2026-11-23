# Black Engine

**2026-11-23 wrap-up checkpoint:** see [docs/REPOSITORY_CHECKPOINT_2026-11-23.md](docs/REPOSITORY_CHECKPOINT_2026-11-23.md). It is the authoritative resume point for the pushed H3.4 snapshot and records the final split-harness verification used at wrap-up.

**2026-11-22 live checkpoint:** Black-Mesh v1 static virtual geometry is accepted for its defined scope (not Nanite parity). Black-Horizon v1/Horizon One has reached **H3.4 / BH-040 sky-view + physical Sun background** on native D3D12/Vulkan. H1.0G/H2 provides the authorable Scene Sun; H3.1 adds validated Earth-like atmosphere physics; H3.2 adds a **256x64 RGBA16F** transmittance LUT with **0.000477672 max CPU/GPU error**; H3.3 adds a **32x32 RGBA16F** approximate multiple-scattering LUT that consumes the real transmittance texture and matches the independent CPU `Psi_ms` oracle with **4.25056e-05 max absolute error** on both APIs. Complete Debug and Release acceptance remains **67/67 enabled passed** in each configuration (68 registered; Vulkan iGPU deliberately disabled). Renderer/FrameGraph atmosphere integration, direct-Sun atmospheric tinting, aerial perspective, filtered IBL, shadows, AO/indirect lighting and broader glTF coverage are **not yet complete**. See [current status](docs/CURRENT_STATUS.md), [Horizon One charter](docs/BLACK_HORIZON_V1_SCOPE_CHARTER.md), [H3 evidence](docs/BLACK_HORIZON_H3.md), and [H1.0G evidence](docs/BLACK_HORIZON_H1_0G.md).

Black Engine is an independent C++23 real-time rendering and engine project focused on first-party systems, explicit backend contracts, and measurable performance. Its current crown subsystem is **Black-Mesh**, a GPU-driven virtualized-geometry system for dense static meshes.

> **Private development snapshot.** This repository is not public or production-released. No open-source license has been selected. Public performance and competitor claims remain evidence-gated.

## Current lighting work — Black-Horizon v1

**Horizon One** is the planned coherent outdoor/indoor lighting stack. H1.0G/H2 completed the Scene Sun foundation; **H3.1-H3.4 now establish atmosphere physics, transmittance, approximate multiple scattering, sky-view radiance and a physical HDR sky/Sun background**. The atmosphere uses validated SI-unit Rayleigh/Mie/ozone inputs and independent CPU references; every native LUT/background stage is cross-API oracle checked rather than an aesthetic gradient. The next engineering gate is **Renderer/FrameGraph atmosphere integration**, followed by atmospheric direct-Sun coupling and aerial perspective. H4/BH-050 then turns sky/HDRI radiance into filtered diffuse/specular IBL. AO remains tied to future indirect/ambient lighting. See [H3 progress](docs/BLACK_HORIZON_H3.md), [H1.0G](docs/BLACK_HORIZON_H1_0G.md), the [scope charter](docs/BLACK_HORIZON_V1_SCOPE_CHARTER.md), [roadmap](docs/BLACK_HORIZON_V1_ROADMAP.md), and [research](research/21-black-horizon-v1-lighting-foundations.md).

## Black-Mesh 1.0 status

The defined **Black-Mesh 1.0 static virtual-geometry milestone is complete**. “100%” here means the scoped milestone below is implemented and accepted; it does **not** mean every future Black-Mesh feature, all of Black Engine, or Nanite parity/superiority is complete.

Implemented and acceptance-tested:

- deterministic clustering, conservative bounds, QEM parents, geometric error, ancestry and recursive spatial LOD;
- robust mixed-LOD seam handling with transactional rejection of malformed/non-manifold cases;
- normal, tangent, UV0, four-influence skinning and per-triangle material sidecars through preprocessing and BSX;
- first-party Wavefront OBJ ingestion: v, vt, vn, f, usemtl, polygon fan triangulation and positive/negative indices;
- BSX v2 preprocessed hierarchy, page topology and independently addressable page payloads;
- asynchronous random-access reads, CPU residency, pinned fallback, prefetch and deterministic LRU;
- D3D12/Vulkan DeviceLocal page upload, fence-gated readiness and exact GPU byte budgets;
- rich streamed-page GPU sidecars for normals, tangents, UV0, joint indices/weights and material IDs;
- GPU cluster feedback, page-request compaction and renderer-owned same-device streaming;
- streamed page-grouped indirect drawing with exact pinned fallback and retirement of monolithic atlas raster geometry;
- conservative previous-frame HZB occlusion with fail-open temporal/camera/resize invalidation;
- D3D12/Vulkan hardware verification and direct-RHI pixel verification.

## Accepted scale gate

The final shared-static acceptance scene uses one **32,768-triangle** preprocessed asset instantiated **320 times**, for **10,485,760 effective source triangles**. This is **not 10M unique triangles** and is **not a Nanite comparison**.

| Backend | Streamed entities | Page batches | Atlas fallbacks | Streaming failures | GPU p50 | GPU p99 |
|---|---:|---:|---:|---:|---:|---:|
| D3D12 | 320 | 6,142 | 0 | 0 | 1.682 ms | 1.731 ms |
| Vulkan | 320 | 6,142 | 0 | 0 | 1.653 ms | 2.307 ms |

These figures apply only to the accepted THINKCOCO workload/hardware.

## Scope boundary

Black-Mesh 1.0 is scoped around **static virtualized geometry**. The page format and GPU residency contract carry skinning/deformation inputs, but skeletal deformation execution, vegetation/wind policy, alpha-tested foliage, displacement-specific policy and a full production shading/material system are outside this 1.0 finish line.

OBJ establishes a real external static-asset path with normals, UVs and material IDs. OBJ does not standardize skinning or tangent data; those streams remain supported through MeshData/BSX for asset producers and future importers.

## Renderer and backends

Native backends exist for Direct3D 12, Direct3D 11, Direct3D 9, Vulkan and OpenGL. Browser/WASM paths exist for WebGL 2, WebGL 1 and WebGPU. The complete compute/storage/dispatch/indirect Black-Mesh path is hardware-verified on **D3D12 and Vulkan**.

D3D12 HZB keeps a pyramid-sized readback-heap compatibility residency reserve on the no-readback path. It performs no hidden per-frame readback; DRED/GPU validation isolated a driver-sensitive copied-depth SRV failure that the reserve stabilizes. Vulkan does not require it.

## Verification

Latest whole-repository verification registers **68 tests: 67 enabled and covered passing in Debug and Release, with 1 deliberately disabled Intel Vulkan-iGPU test**. The 2026-11-23 wrap-up used split CTest coverage for the D3D12 entries because the monolithic Windows CTest driver can hang at the documented D3D12 wrapper boundary; see `docs/REPOSITORY_CHECKPOINT_2026-11-23.md`. Disabled is not pass.

Final logs:
- build/bm91-clean-final-debug-build.log
- build/bm91-clean-final-debug-ctest.log
- build/bm91-clean-final-release-build.log
- build/bm91-clean-final-release-ctest.log
- build/bm91-clean-final-10m-d3d12.log
- build/bm91-clean-final-10m-vulkan.log

## Claims boundary

**No claim of Nanite parity or superiority is currently made.** A fair comparison requires equivalent imported assets, camera paths, output quality, hardware, memory accounting and reproducible side-by-side measurements.

## Documentation

- docs/CURRENT_STATUS.md — current accepted state
- docs/KNOWN_FAILURES.md — caveats and intentionally unverified areas
- docs/NEXT.md — post-1.0 work
- docs/MASTER_PLAN.md — broader plan
- research/BLACK_MESH_FINDINGS.md — research notes

Black Engine and Black-Mesh remain under active private development. Public visibility, publishing and release decisions require separate explicit approval.
