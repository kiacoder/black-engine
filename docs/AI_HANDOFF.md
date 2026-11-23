# Black-Mesh — AI continuation handoff

**2026-11-23 authoritative handoff:** start with [REPOSITORY_CHECKPOINT_2026-11-23.md](REPOSITORY_CHECKPOINT_2026-11-23.md). It captures the exact H3.4 repository state, final verification method, next task, and preservation rules for this pushed snapshot.

**2026-11-22 cross-project continuation:** This handoff remains authoritative about *Black-Mesh v1*. The active Black-Horizon path has reached **H3.4 / BH-040 sky-view + physical Sun background**. H1.0G/H2 owns the Scene Sun; H3.1 adds validated SI-unit Rayleigh/Mie/ozone atmosphere physics; H3.2 adds a native **256x64 RGBA16F** transmittance LUT with **0.000477672 max CPU/GPU error**; H3.3 consumes that texture in a **32x32 RGBA16F** approximate multiple-scattering pass and matches the independent CPU `Psi_ms` oracle with **4.25056e-05 max error** on D3D12/Vulkan. Complete Debug/Release builds remain accepted and monolithic CTest passes **67/67 enabled tests** in each configuration (68 registered, Vulkan-iGPU deliberately disabled). The immediate next Horizon gate is **Renderer/FrameGraph atmosphere integration**, then atmospheric direct-Sun coupling and aerial perspective; H4/BH-050 filtered skylight/IBL follows. See [H3 engineering record](BLACK_HORIZON_H3.md), [Horizon charter](BLACK_HORIZON_V1_SCOPE_CHARTER.md), and [research synthesis](../research/21-black-horizon-v1-lighting-foundations.md).

**Date:** 2026-11-20
**Machine:** THINKCOCO (Windows, NVIDIA RTX 4060 Laptop GPU)
**Repository:** `C:\Users\kiacoder\black-engine`
**Branch:** `main`
**Scope:** Black-Mesh static virtualized geometry. Do not interpret this as completion of all Black Engine.

## Mission state

The defined **Black-Mesh 1.0 static virtual-geometry milestone is complete**.

**Do not rename current work to Black-Mesh v2.** The project remains on the **v1 / 1.x line** unless Kia explicitly declares a major-version change. The active post-1.0 CPU-GPU architecture rewrite is currently **18% complete / 82% remaining** after BM-CPU-05; that percentage belongs only to the rewrite track and does not alter the 1.0 scope's 100% completion.

Latest profiling on the 1920x1080 D3D12 full-HZB 10.48M-effective workload: CPU p50 ~118.179 ms, renderer-reported GPU p50 ~1.916 ms; main-command/queue backpressure ~56.051 ms, HZB query prep ~22.686 ms, streamed draw planning ~16.140 ms, visibility feedback ~7.169 ms. The former uninstrumented pre-command gap is fully attributed (residual ~0.001 ms). Detailed BM-CPU-01..05 history is in `C:\Users\kiacoder\Desktop\work.md`.

“100%” means the accepted 1.0 scope is implemented and verified. It does **not** mean Nanite parity/superiority, every future Black-Mesh feature, universal asset-format support, skeletal deformation rendering, foliage, or all of Black Engine is complete.

Source and tests outrank documentation if they disagree.

## Accepted 1.0 architecture

Black-Mesh 1.0 includes:

- deterministic lossless source clustering plus connected topology-aware clustering;
- QEM parent representations, conservative geometric error, source ancestry and recursive spatial LOD;
- mixed-LOD seam handling with balancing, curved/non-planar boundaries and transactional rejection of malformed/non-manifold cases;
- CPU reference LOD/oracle paths and D3D12/Vulkan GPU hierarchy traversal;
- BSX v2 preprocessed hierarchy, deterministic page topology and independently addressable page payloads;
- exact random-access page ranges and asynchronous page reads;
- bounded CPU residency with pinned coarse fallback, deterministic LRU and prefetch;
- D3D12/Vulkan DeviceLocal GPU page residency with fence-gated publication and exact byte accounting;
- renderer-driven GPU cluster feedback and compacted page requests;
- page-grouped streamed indirect drawing;
- exact pinned streamed fallback and reversible retirement of monolithic atlas raster geometry;
- previous-frame conservative HZB occlusion with fail-open camera/transform/resize invalidation;
- normals, tangents, UV0, four-influence joint indices/weights and per-triangle material IDs carried through supported preprocessing, BSX pages and GPU residency;
- first-party Wavefront OBJ ingestion for `v`, `vt`, `vn`, `f`, `usemtl`, polygon fan triangulation and positive/negative indices.

## External-asset acceptance

The representative OBJ fixture is a 32x24 connected quad surface:

- 825 imported vertices;
- 768 polygon faces -> 1,536 indexed triangles;
- full UV0 and normal streams;
- three deterministic material regions;
- a final face using relative negative indices.

The first-party `ImportObjMesh` path imports it, then the acceptance test drives the result through recursive Black-Mesh preprocessing, flattened GPU hierarchy generation, deterministic page layout, BSX serialization/mapped reload and per-page decode. Every decoded page preserves the imported normal/UV/material sidecars.

OBJ is the accepted external static path for 1.0. glTF/FBX and broader production import formats are post-1.0 work.

## Production-scale acceptance

The accepted shared-static scale gate uses one 32,768-triangle preprocessed asset instantiated 320 times:

- effective source triangles: **10,485,760**;
- zero manually authored LOD meshes;
- 1 shared immutable geometry build / 319 reuse hits;
- 320 streamed draw entities;
- 6,142 streamed page batches;
- 0 atlas fallback entities at acceptance;
- 0 streaming failures.

Latest Release evidence on THINKCOCO:

| Backend / resolution | GPU p50 | GPU p95 | GPU p99 |
|---|---:|---:|---:|
| D3D12 1280x720 full HZB | 1.669 ms | 1.708 ms | 1.720 ms |
| D3D12 1920x1080 full HZB | 1.855 ms | 2.243 ms | 2.486 ms |
| D3D12 2560x1440 full HZB | 2.010 ms | 2.144 ms | 2.405 ms |
| Vulkan 1280x720 full HZB | 1.635 ms | 1.684 ms | 1.689 ms |

This is **10M+ effective shared-static geometry**, not 10M unique source geometry and not a Nanite comparison.

## D3D12 HZB compatibility note

Production-scale testing exposed an NVIDIA/D3D12 driver-sensitive removal in the first copied-depth HZB SRV reduction dispatch on the no-readback path. DRED and GPU validation isolated the failure.

The retained workaround still owns a D3D12-only, pyramid-sized readback-heap compatibility residency reserve; it is never bound, copied to or mapped per frame. In addition, standard tight-pitch D3D12 render widths now copy D32 depth bits directly into HZB level 0 and begin compute reduction at level 1, avoiding the failing copied-depth SRV dispatch entirely. `RecordBuild` restores the depth texture to `DepthAttachment` after the copy. This is verified at 1280x720, 1920x1080 and 2560x1440 on the RTX 4060 Laptop GPU. Vulkan does not use this D3D12-specific path.

## Verification baseline

Current verification registers **68 tests**:

- Debug: **67/67 enabled passed**, 0 failed, 1 disabled (68 registered).
- Release: **67/67 enabled passed**, 0 failed, 1 disabled (68 registered).
- Disabled: `rhi_vulkan_igpu`; disabled is not pass.
- D3D12 and Vulkan renderer/HZB/streaming paths are hardware verified.
- `git diff --check` must remain clean apart from line-ending warnings.

Current post-1.0 exact-tree logs:

- `build/hzb-fix-final-debug-build.log`
- `build/hzb-fix-final-debug-ctest.log`
- `build/hzb-fix-final-release-build.log`
- `build/hzb-fix-final-release-ctest.log`
- `build/hzb-1080-fixed-10m.log`
- `build/hzb-1440-fixed-10m.log`
- `build/hzb-720-fixed-10m.log`

## Scope boundaries after 1.0

These are post-1.0 research or engine-adjacent work, not missing requirements for the completed static milestone:

- glTF/FBX and broader import formats;
- full material/shading resolve consuming resident sidecars;
- skeletal deformation execution; joint/weight residency already exists;
- foliage, alpha-tested thin vegetation and wind-specific LOD;
- a direct texture-SRV D3D12 HZB path that could remove the compatibility reserve;
- 10M unique-geometry / larger photogrammetry scenes;
- paired, equivalent-quality Nanite comparisons.

No Nanite parity, superiority, production VRAM-saving or universal performance claim is established.

## Git / publishing discipline

The repository is private. No commit, push, visibility change or publication is implied by the 1.0 acceptance work. Git mutations still require explicit user authorization.

Use serial builds/tests (`--parallel 1` / `-j 1`) and hidden/offscreen test windows where possible. Never terminate unrelated user processes.
