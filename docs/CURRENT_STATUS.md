# Black-Mesh — current implementation status

**2026-11-23 authoritative wrap-up:** [REPOSITORY_CHECKPOINT_2026-11-23.md](REPOSITORY_CHECKPOINT_2026-11-23.md) is the resume point for the current whole-engine snapshot. The older dated sections below remain evidence/history.

**2026-11-22 whole-engine supplement:** See [REPOSITORY_CHECKPOINT_2026-11-21.md](REPOSITORY_CHECKPOINT_2026-11-21.md) for checkpoint lineage. Black-Mesh remains v1/1.x. Horizon One is now accepted through **H3.4 / BH-040 sky-view + physical Sun background**. H1.0G/H2 owns the authoritative Scene Sun. H3.1 provides validated SI-unit Rayleigh/Mie/ozone atmosphere physics; H3.2 provides the **256x64 RGBA16F** transmittance LUT with **0.000477672 max CPU/GPU error**; H3.3 consumes that LUT in a **32x32 RGBA16F** isotropic multiple-scattering pass and matches the independent CPU `Psi_ms` oracle with **4.25056e-05 max error** on D3D12/Vulkan. Complete Debug and Release builds succeed and monolithic CTest passes **67/67 enabled tests** in each configuration (68 registered; one deliberately disabled Vulkan-iGPU test). The active next quality gate is **Renderer/FrameGraph atmosphere integration**, followed by direct-Sun atmosphere coupling and aerial perspective. Filtered IBL follows at H4/BH-050; AO remains reserved for indirect/ambient lighting. See [H3 evidence](BLACK_HORIZON_H3.md) and [H1.0G evidence](BLACK_HORIZON_H1_0G.md).

**Snapshot:** 2026-11-20 — THINKCOCO / Windows / NVIDIA GeForce RTX 4060 Laptop GPU
**Scope:** Black-Mesh static virtualized-geometry milestone only. This is not a claim that all of Black Engine is complete.
**Publishing:** private development state; public release/visibility requires separate explicit approval.

## Executive status

**Accepted Black-Mesh 1.0 completion: 100% of the defined static virtual-geometry scope.**

**Versioning clarification:** the project is still on the **Black-Mesh v1 / 1.x line**. Post-1.0 optimization and architecture work does not imply Black-Mesh v2. A major-version change requires an explicit project decision.

**Current post-1.0 optimization track:** the CPU-GPU architecture rewrite is **18% complete / 82% remaining** after BM-CPU-05. This percentage is separate from the accepted Black-Mesh 1.0 completion percentage. The latest full-HZB 1920x1080 profile remains strongly CPU-bound (~118.179 ms p50 CPU versus ~1.916 ms renderer-reported GPU p50); the largest current CPU costs are main-command/queue backpressure (~56.051 ms), HZB query preparation (~22.686 ms), streamed draw planning (~16.140 ms) and visibility feedback (~7.169 ms). See `C:\Users\kiacoder\Desktop\work.md` for the task-by-task ledger.

The accepted scope now covers external static-asset ingestion, preprocessing, persistent virtualized asset data, random-access streaming, bounded CPU/GPU residency, renderer-driven demand, streamed indirect drawing, conservative HZB occlusion, rich attribute sidecar residency and production-scale shared-static acceptance on D3D12/Vulkan.

This completion marker does **not** establish Nanite parity or superiority and does not include every future material, animation, foliage or importer feature.

## Accepted implementation

### Asset and preprocessing

- Deterministic source clustering and connected topology-aware clustering.
- QEM parent representations with conservative geometric-error bounds.
- Recursive spatial LOD, source ancestry, balancing and mixed-LOD seam handling.
- Transactional rejection of malformed/non-manifold/ambiguous seam cases.
- Normal, tangent, UV0, four-influence joint indices/weights and per-triangle material sidecars preserved through supported preprocessing/BSX paths.
- First-party Wavefront OBJ ingestion for v/vt/vn/f/usemtl, fan triangulation and positive/negative indices.
- Representative imported OBJ acceptance fixture: 32x24 connected quad surface, 825 imported vertices and 1,536 triangles, UV0, normals and three material regions.

### Persistent virtualized asset

- BSX v2 stores the source mesh, preprocessed GPU hierarchy, deterministic page topology and independently addressable page payloads.
- Exact page file ranges allow mapping-independent random-access reads.
- Page decode reconstructs stable logical cluster IDs and all present sidecar streams transactionally.
- Pinned coarse fallback pages and deterministic cluster-to-page mappings are persisted and validated.

### Streaming and residency

- Asynchronous random-access page I/O and owner-thread streaming orchestration.
- Explicit nonresident/requested/resident CPU page states and bounded deterministic LRU.
- D3D12/Vulkan DeviceLocal GPU page cache with fence-gated publication.
- Exact GPU byte accounting includes vertices, expanded R32 indices and all present rich sidecars.
- Pinned fallback, active-page protection, temporal warmth and speculative prefetch are budget-safe.
- GPU-selected cluster feedback drives renderer-owned same-device page demand.
- GPU page-request compaction is filtered against residency and publishes duplicate-free logical page sets.

### Renderer consumption

- Page-grouped streamed indirect draw plans use page-local vertex/index buffers and stable logical cluster metadata.
- Rich page-local normals/tangents/UV/joints/weights/material buffers travel with draw batches for downstream consumers.
- Exact pinned streamed fallback prevents geometry holes while fine pages arrive.
- Once streaming is proven safe, monolithic atlas raster geometry can retire reversibly.
- Previous-frame conservative HZB occlusion fails open on camera/selection/resize uncertainty.
- D3D12/Vulkan renderer paths are hardware verified.

## D3D12 HZB compatibility note

A production-scale multi-atlas D3D12 acceptance run exposed an NVIDIA driver-sensitive failure when the HZB copied-depth SRV was used on the no-readback path. DRED and GPU validation isolated the removal to the first HZB reduction dispatch.

The D3D12-only, pyramid-sized readback-heap **compatibility residency reserve** remains retained and is never copied to or mapped per frame. A post-1.0 high-resolution fix now bypasses the problematic base-level SRV dispatch whenever the D32 copy row pitch is tight: D32 bits copy directly into HZB level 0, reduction begins at level 1, and the depth texture is restored to `DepthAttachment` immediately after the copy. Full HZB is hardware verified on the RTX 4060 Laptop GPU at 1280x720, 1920x1080 and 2560x1440. Vulkan does not use the reserve or this D3D12-specific fast path.

## Final exact-state verification

CTest registers **68 tests**:

- Debug: **67/67 enabled passed**, 0 failed, 1 disabled (68 registered).
- Release: **67/67 enabled passed**, 0 failed, 1 disabled (68 registered).
- Disabled: Intel Vulkan-iGPU test; disabled is not pass.
- `git diff --check`: pass; only line-ending warnings were emitted.

Current post-1.0 regression logs:
- build/hzb-fix-final-debug-build.log
- build/hzb-fix-final-debug-ctest.log
- build/hzb-fix-final-release-build.log
- build/hzb-fix-final-release-ctest.log
- build/hzb-1080-fixed-10m.log
- build/hzb-1440-fixed-10m.log
- build/hzb-720-fixed-10m.log

## 10M+ shared-static acceptance

One 32,768-triangle Black-Mesh asset is instantiated 320 times:

- effective source triangles: **10,485,760**
- zero manual LOD meshes
- shared immutable geometry build: 1
- shared reuse hits: 319
- streamed entities: 320
- streamed page batches: 6,142
- atlas fallback entities at acceptance: 0
- streaming failures: 0

Latest Release GPU frame evidence:

| Backend / resolution | GPU p50 | GPU p95 | GPU p99 |
|---|---:|---:|---:|
| D3D12 1280x720 full HZB | 1.669 ms | 1.708 ms | 1.720 ms |
| D3D12 1920x1080 full HZB | 1.855 ms | 2.243 ms | 2.486 ms |
| D3D12 2560x1440 full HZB | 2.010 ms | 2.144 ms | 2.405 ms |
| Vulkan 1280x720 full HZB | 1.653 ms | 2.245 ms | 2.307 ms |

Logs:
- build/hzb-720-fixed-10m.log
- build/hzb-1080-fixed-10m.log
- build/hzb-1440-fixed-10m.log
- build/bm91-clean-final-10m-vulkan.log

This is **10M+ effective shared-static geometry**, not 10M unique source triangles. It is an internal Black-Mesh acceptance workload, not an Unreal Nanite comparison.

## Scope boundaries after 1.0

The following are valid future work, not missing requirements for this completed 1.0 scope:

- glTF/FBX and broader production import formats; OBJ currently provides the accepted external static path.
- Full material/shading resolve using the resident sidecars.
- Skeletal deformation execution; joint/weight data residency is present, but animated deformation rendering is not part of the static 1.0 finish line.
- Foliage, alpha-tested thin vegetation, wind and vegetation-specific LOD policy.
- Direct texture-SRV D3D12 HZB path that could remove the compatibility reserve.
- 10M unique-geometry or larger photogrammetry stress scenes.
- Fair equivalent-quality Nanite comparisons.

## Claims boundary

No Nanite parity, superiority, production VRAM saving or universal performance claim is established by this milestone. Any such claim needs a separately designed paired benchmark with equivalent assets, camera paths, output quality, hardware and memory accounting.

## Worktree state

The accepted implementation is in the live worktree. No commit or push is implied by this document; Git mutations require explicit authorization.
