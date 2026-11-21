# Black Engine

**2026-11-21 live checkpoint:** Black-Mesh v1 static virtual geometry is accepted for its defined scope (not Nanite parity). Black-Horizon v1/Horizon One is an active lighting project; graphics resource infrastructure H0.1A, H0.1B, H0.1C.1 and H0.1C.2 are GPU-verified on D3D12/Vulkan. Current enabled regression baseline: **57/57 Debug and 57/57 Release passed**, one registered Vulkan iGPU test disabled. Atmosphere, HDR, IBL, shadows and multi-resource lighting descriptors are **not yet implemented**. For scope, progress and sources see [current status](docs/CURRENT_STATUS.md), [Horizon One charter](docs/BLACK_HORIZON_V1_SCOPE_CHARTER.md) and [2026 checkpoint](docs/REPOSITORY_CHECKPOINT_2026-11-21.md).

Black Engine is an independent C++23 real-time rendering and engine project focused on first-party systems, explicit backend contracts, and measurable performance. Its current crown subsystem is **Black-Mesh**, a GPU-driven virtualized-geometry system for dense static meshes.

> **Private development snapshot.** This repository is not public or production-released. No open-source license has been selected. Public performance and competitor claims remain evidence-gated.

## Current lighting work — Black-Horizon v1

**Horizon One** is the planned coherent outdoor/indoor lighting stack. Verified infrastructure through **H0.1C.2** includes GPU-tested D3D12/Vulkan RGBA8 sampled textures, fence-safe descriptor snapshots, D3D12 paged descriptor allocation, and versioned logical texture bindings (including GPU-tested slot 3). Its sun, atmosphere, skylight, reflections, HDR, shadows and bounded GI are **not yet implemented as a complete production renderer**. Next engineering gate: **H0.1C.3 multi-resource texture/light-buffer binding**. See [scope charter](docs/BLACK_HORIZON_V1_SCOPE_CHARTER.md), [roadmap](docs/BLACK_HORIZON_V1_ROADMAP.md), [research](research/21-black-horizon-v1-lighting-foundations.md) and [private checkpoint](docs/REPOSITORY_CHECKPOINT_2026-11-21.md).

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

Latest accepted exact-state verification registers **51 tests: 50 enabled passing in Debug and 50 enabled passing in Release, with 1 disabled Intel Vulkan-iGPU test**. Disabled is not pass.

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
