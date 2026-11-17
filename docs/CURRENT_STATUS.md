# Black-Mesh — current implementation status

**Snapshot:** 2026-11-17 (THINKCOCO, Windows, NVIDIA GeForce RTX 4060 Laptop GPU)
**Repository:** C:\Users\kiacoder\black-engine
**Branch:** main
**Private GitHub checkpoint:** implementation snapshot commit `41ec3021a214deb61d02eea2856e939dd35e95f7` is preserved on `https://github.com/kiacoder/black-engine`. The repository is **PRIVATE**, the default branch is `main`, and GitHub Pages is disabled.
**Publishing:** repository must remain private. Public visibility and GitHub Pages require separate explicit approval.

> **Scope:** Finish and optimize Black-Mesh only. Do not interpret this as a request to finish all of Black Engine. The ambition is to exceed Unreal Nanite, but superiority must be demonstrated with fair, reproducible benchmarks and image-quality/correctness evidence. It is not currently proven.

## 1. Executive status

Black-Mesh has progressed beyond the earlier CPU-selected LOD prototype. The current private-snapshot implementation includes a persistent GPU LOD atlas, renderer integration for GPU coarse/fine LOD traversal, GPU culling and count-buffer indirect drawing on D3D12/Vulkan, plus local-space atlas transforms, transform-only bounds updates and production-attribute sidecar work.

**Estimated Black-Mesh completion: ~58% complete / ~42% remaining.** This is an engineering estimate, not a measured checklist or test score. It is deliberately conservative: major production geometry, asset, streaming, occlusion, stress and benchmark gates remain.

### Implemented foundation

1. Deterministic lossless source clustering and conservative cluster bounds.
2. CPU reference hierarchy and GPU compacted-frontier visibility.
3. QEM parent representations, conservative geometric-error estimation, source ancestry and recursive spatial LOD.
4. CPU runtime LOD reference with hysteresis, 2:1 balancing, curved/non-planar seam morphing, reversed-winding robustness, near-coincident canonicalization, simple manifold hole-loop repair and transactional rejection of non-manifold/ambiguous boundaries.
5. Recursive spatial LOD now uses connected base clustering within that builder to preserve source-edge topology; the general source-ingestion clusterer remains a separate Morton-based path.
6. Persistent multi-resolution GPU LOD atlas construction and validation.
7. D3D12/Vulkan GPU LOD selection/traversal integrated with renderer GPU culling and count-buffer indirect draw.
8. Local-space atlas geometry; entity transforms update compact bounds records rather than rebuilding/re-uploading immutable atlas geometry.
9. CPU oracle checks and hidden-window renderer tests.

### Critical limits

This is not yet a production-complete virtualized geometry system. Optional normals, tangents, UV0 and per-triangle material IDs now propagate through clustering, QEM simplification and compatible seam stitching, but skinning/deformation and production shading/material resolve remain open. Seam handling now covers curved/non-planar paths, reversed winding, near-coincident canonicalization, multi-patch corners and a simple hole-loop, but complex/multiple holes and broader multi-neighbor topology remain open. Robust HZB occlusion, production asset ingestion, virtual page residency/streaming, production-scale memory budgets and a 10M+ triangle acceptance scene remain open. There is no demonstrated Nanite parity, superiority, end-to-end speedup, or production VRAM-saving claim.

## 2. Latest verified tests

### Focused Black-Mesh Debug group

**17/17 passed, 0 failed.** The focused group includes CPU Black-Mesh tests and D3D12/Vulkan GPU renderer tests.

- GPU LOD atlas D3D12 and Vulkan: pass.
- GPU culling D3D12 and Vulkan: pass.
- GPU LOD camera near/far and return-to-detail checks: pass.
- CPU oracle and selected-cluster/source-triangle coverage checks: pass.
- Transform-only atlas update checks: pass for uniform scale and affine rotation/translation/non-uniform scale.
- git diff --check: exit 0.
- No assistant-created Black-Mesh test process remained after the completed run.

### Full solution regression

The full Debug and Release builds and CTest suites were run serially on 2026-11-17. CTest currently registers 42 tests: 41 enabled plus one disabled Intel Vulkan-iGPU test.

| Configuration | Build | Enabled tests | Failed | Disabled |
|---|---:|---:|---:|---:|
| Debug | Pass | 41/41 | 0 | 1 |
| Release | Pass | 41/41 | 0 | 1 |

The disabled test is the Intel Vulkan-iGPU test. It is not a pass. Logs:
- build/blackmesh-full-debug-build.log
- build/blackmesh-full-debug-ctest.log
- build/blackmesh-full-release-build.log
- build/blackmesh-full-release-ctest.log

Focused logs:
- build/blackmesh-local-atlas-debug-build.log
- build/blackmesh-local-atlas-focused-debug-ctest.log
- build/blackmesh-gpu-lod-debug-test.log
- build/blackmesh-gpu-lod-vulkan-debug-test.log
- build/blackmesh-gpu-culling-d3d12-debug-test.log
- build/blackmesh-gpu-culling-vulkan-debug-test.log

### Latest recursive spatial LOD terrain regression

The 64x64 procedural terrain test contains **7,938 source triangles** and produces **4,210 triangles** at the first parent level. It creates 11 identity-preserving patches and 70 reduced patches. Exact source ancestry validation passes.

The current optimization chain was re-profiled from the actual rebuilt binary. A fresh profiled pre-pass baseline for this source state was **6,459 ms Debug**. Three measured changes were retained:

- exact nearest-surface queries now use a deterministic triangle BVH with AABB pruning; the subdivision samples and point-to-triangle distance math are unchanged;
- spatial seam validation caches each parent mesh's boundary edges once instead of rebuilding an edge-count map for every seam query;
- QEM performs full bow-tie/vertex-link manifold validation on entry, then skips rebuilding that redundant link graph after topology-preserving interior collapses that pass the link condition; boundary vertices remain protected.

Two experiments were rejected and reverted because evidence did not justify them: unordered topology containers were effectively neutral, and naive parallel parent builds regressed the fixture to 6.944 s.

Current identical-fixture timings:
- Debug: **2,961 / 2,891 / 3,324 ms**; median **2,961 ms**
- Debug validation: **43 / 43 / 48 ms**
- Release: **291 / 328 / 282 ms**; median **291 ms**
- Release validation: **4 / 7 / 4 ms**
- output remains **7,938 -> 4,210 triangles**, 11 identity patches, 70 reduced patches
- cumulative fixture error remains **3.02475 mesh units**

Against the fresh rebuilt 6,459 ms profiled Debug baseline, the current ~3.05 s profiled run is about **52.7% lower**. The older 24,444 ms historical timing is retained only as history because it came from an older binary/source state and is not used for the current speedup claim.

The BVH cut representative ~250-triangle parent error queries from roughly 0.54-0.58 million exact point-triangle tests to about 18-20 thousand while preserving the geometric-error test results. Seam validation fell from hundreds of milliseconds across the two terrain levels to single-digit milliseconds. The remaining preprocessing cost is dominated by parent/QEM construction and conservative error evaluation; larger production-scale fixtures remain required.

Latest combined verification after the preprocessing changes and concurrent P0-B GPU hardening:
- full Debug build: pass
- full Debug CTest: **40/40 enabled passed**, 0 failed, one Intel Vulkan-iGPU test disabled
- full Release build: pass
- full Release CTest: **40/40 enabled passed**, 0 failed, one Intel Vulkan-iGPU test disabled
- git diff --check: pass (line-ending warnings only)

Evidence:
- build/blackmesh-bvh-recursive-profile.log
- build/linkopt-profile.log
- build/repeat-linkopt-1.log through repeat-linkopt-3.log
- build/repeat-release-session-1.log through repeat-release-session-3.log
- build/blackmesh-latest-debug-build.log
- build/blackmesh-latest-debug-ctest.log
- build/blackmesh-session-release-build.log
- build/blackmesh-session-release-ctest.log
## 3. GPU LOD renderer path

The latest verified GPU LOD path includes:
- Persistent atlas storage and BFS-packed hierarchy node records.
- Correct root remapping into the packed node order.
- A final sentinel frontier buffer so each hierarchy level can safely bind the next frontier.
- Correct selection semantics: descending selects base children; retaining a coarse node selects its coarse representation.
- D3D12 and Vulkan shader variants, with generated SPIR-V/header integration.
- Atlas geometry stored in local space; entity WVP is supplied at draw time.
- Transform changes update compact world-space node/cluster bounds, not immutable atlas geometry.
- Oracle/readback validation is opt-in for normal runtime camera movement to avoid a synchronous GPU stall; tests enable it explicitly.
- Source ancestry stored in contiguous CSR-style arrays.
- Duplicate persistent CPU hierarchy storage removed from the atlas.
- Immutable root-frontier data is not needlessly re-uploaded every frame.

### First P0-B GPU LOD hardening checkpoint

The first adversarial pass now covers malformed hierarchy records, exact frontier-capacity invariants, empty-scene zero-work behavior, deep one-root all-fine/all-coarse traversal, an independently located genuine mixed-depth frontier, stable repeated frames, two simultaneous GPU LOD entities, live removal of one/all atlas entities, and post-retirement rebuild on both D3D12 and Vulkan.

This testing exposed a real cross-backend renderer bug: atlas-only multi-entity scenes opened `GpuTimestampScope::IndirectDraw` once per atlas, but the RHI timestamp contract permits one pair per scope per frame. The second entity therefore failed with `BeginGpuTimestamp: scope already active or recorded for this frame`. `renderer.cpp` now owns one IndirectDraw timestamp pair around the complete atlas draw loop and aggregates CPU indirect-recording time across that loop.

Verification after the fix:
- adversarial subset: **3/3 passed** (`black_mesh_gpu_lod`, D3D12 atlas renderer, Vulkan atlas renderer)
- focused Black-Mesh Debug group: **17/17 passed**
- full Debug: **40/40 enabled passed**, one Intel Vulkan-iGPU test disabled
- full Release: **40/40 enabled passed**, one Intel Vulkan-iGPU test disabled
- `git diff --check`: pass (line-ending warnings only)

Evidence:
- build/blackmesh-p0b-capacity-ctest.log
- build/blackmesh-p0b-mixed-ctest.log
- build/blackmesh-p0b-retirement-ctest.log
- build/blackmesh-p0b-focused-debug-ctest.log
- build/blackmesh-p0b-full-debug-build.log
- build/blackmesh-p0b-full-debug-ctest.log
- build/blackmesh-p0b-full-release-build.log
- build/blackmesh-p0b-full-release-ctest.log

### P0-B leaf counter/output bounds hardening

Leaf emission now carries explicit compacted-payload, cluster-record and indirect-draw capacities alongside the six frustum planes. D3D12 HLSL and Vulkan GLSL reject overflow-poisoned or over-capacity encoded counts before payload reads, reject out-of-range cluster IDs, and reserve indirect draw slots with a bounded atomic CAS so `drawCount` cannot exceed the declared argument capacity.

Direct D3D12 hardware coverage includes malformed encoded count, out-of-range compacted cluster ID, and a two-visible-cluster/one-draw-slot saturation race. The Vulkan GLSL leaf module was regenerated from the matching canonical source with Android `glslangValidator` and validated with `spirv-val`; focused D3D12/Vulkan culling, atlas and RHI tests pass in Debug and Release.

Latest verification:
- focused Debug modern-backend matrix: **6/6 passed**
- focused Release modern-backend matrix: **6/6 passed**
- full Debug: **40/40 enabled passed**, one Intel Vulkan-iGPU test disabled
- full Release: **40/40 enabled passed**, one Intel Vulkan-iGPU test disabled

Evidence:
- build/blackmesh-leaf-hardening-focused-ctest.log
- build/blackmesh-leaf-hardening-release-focused-ctest.log
- build/blackmesh-leaf-hardening-full-debug-ctest.log
- build/blackmesh-leaf-hardening-full-release-ctest.log
- build/blackmesh-leaf-capacity-d3d12-test.log

### First P0-C atlas reuse / memory checkpoint

Structural scene reconciliation now preserves an unchanged entity's existing CPU LOD runtime and GPU atlas when another entity is added or removed. This avoids rebuilding a survivor's hierarchy/atlas merely because a neighboring scene entity changed.

Entities that reference the exact same immutable `MeshData` owner now share the local-space atlas vertex buffer, index buffer and hierarchy child-reference buffer through a weak ownership-keyed cache. Per-instance world-space node/cluster bounds, frontiers, counters, indirect arguments, readback and transforms remain private. The last live atlas user retires the shared GPU buffers; removing one of multiple users leaves the payload resident.

New diagnostics expose shared-geometry builds, reuse hits, resident immutable GPU/CPU bytes and duplicate GPU-upload/CPU-copy bytes avoided. The current two-entity 1,024-triangle-per-entity hardware stress fixture reports **114,608 bytes shared GPU residency**, **42,052 bytes shared immutable CPU residency**, **141,384 bytes of duplicate GPU uploads avoided**, and **51,940 bytes of duplicate CPU copies avoided** on both D3D12 and Vulkan. The fixture also proves survivor residency, last-user release to zero, and clean payload recreation after re-add.

Latest combined-source verification after the extended P0-C sharing pass:
- focused Black-Mesh Debug: **17/17 passed**
- direct GPU LOD atlas acceptance: Debug/Release on both D3D12 and Vulkan pass
- full Debug: **41/41 enabled passed**, 0 failed, one disabled
- full Release: **41/41 enabled passed**, 0 failed, one disabled
- `git diff --check`: pass at the latest inspection before this documentation sync; recheck after edits

Evidence:
- build/blackmesh-p0c-reconcile-reuse-ctest.log
- build/blackmesh-p0c-shared-geometry-ctest.log
- build/blackmesh-p0c-shared-diag-ctest-v.log
- build/blackmesh-p0c-focused-debug-ctest.log
- build/blackmesh-p0c-full-debug-build.log
- build/blackmesh-p0c-full-debug-ctest.log
- build/blackmesh-p0c-full-release-build.log
- build/blackmesh-p0c-full-release-ctest.log

The P0-C sharing pass now also moves immutable CPU atlas mirrors into the same shared payload: local node/cluster records, child references, triangle counts, CSR source-triangle ancestry, packed root nodes and hierarchy level counts are shared across entities with the same immutable `MeshData` owner. Per-instance atlases retain transformed world records and mutable traversal/output state. Diagnostics expose shared CPU resident bytes and duplicate CPU bytes avoided; Debug/Release direct D3D12 and Vulkan atlas tests pass, and the remaining enabled suite passes **39/39** in each configuration (for **41/41 enabled total** when the two direct atlas tests are included).

The failure-injection fixture also runs unattended now: `Renderer::Fail()` honors `BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS=1`, and the hidden-window GPU LOD atlas test sets/restores that variable so expected fail-closed cases cannot block on a modal Windows dialog.

This is still not full memory virtualization: preprocessing/runtime ownership outside the shared atlas payload, mutable per-instance traversal buffers, production-scale VRAM/staging/descriptor measurements, bounded cache eviction and device-loss recovery remain open.

Treat these as a private development snapshot, not a public release. See docs/WORKTREE_CHECKPOINT.md for snapshot/repository rules and docs/AI_HANDOFF.md for continuation guidance.

## 4. Git/worktree reality

The live worktree is defined by `git status`; this document deliberately does not duplicate a path-by-path dirty-file inventory. The 2026-11-17 private-snapshot task explicitly authorizes committing the accumulated Black-Mesh work and pushing it to a **private** GitHub repository.

`git diff --check` must pass before the snapshot commit. A repository secret scan must find no credential/private-key material. After the snapshot push, future destructive Git operations, commits, pushes or visibility changes require explicit user authorization.

See `docs/WORKTREE_CHECKPOINT.md` for the snapshot scope and preservation/publishing rules.

## 5. Immediate next engineering work

1. Continue production-scale P0 acceptance: stress the now-explicit multi-view/projected-error policy and shared residency/memory behavior on larger scenes. Deterministic post-submit backend-failure recovery and fence-safe retirement are verified; true OS/driver device recreation remains a separate engine-level feature.
2. Continue P0-C: measure larger-asset CPU/GPU resident, staging and descriptor memory; define bounded shared-payload cache invalidation/eviction; reduce any remaining duplicated preprocessing/runtime state where ownership is safe.
3. Continue P1 geometry quality: broaden the verified curved/non-planar, two-seam corner, reversed-winding, near-coincident and simple manifold hole-loop stitcher to complex/multiple holes and richer multi-neighbor topology. Normals, tangents, UV0 and material IDs now have verified propagation/stitch semantics; future deformation/skinning remains open.
4. Continue P2 clustering quality: measure connected-cluster compactness/skinny tails across representative assets; the final-three-group tail balancer is now verified.
5. Implement conservative HZB occlusion with explicit depth convention and temporal invalidation.
5. Define a versioned Black-Mesh asset payload and robust asynchronous page residency/streaming/eviction.
6. Build repeatable 10M+ triangle scenes; measure preprocessing, CPU/GPU frame time, memory, selected clusters, overdraw and image quality.
7. Run fair paired comparisons against Unreal Nanite on equivalent assets, camera paths, output quality and hardware. Only then discuss superiority.

## 6. Test-window and laptop rules

- Prefer hidden/offscreen tests; do not open visible test windows unless unavoidable.
- When a test finishes, collect its exit code/output and immediately ensure its own window/process has exited.
- Never terminate unrelated user processes.
- Serialize expensive builds and CTest runs (--parallel 1 / -j 1).
- Capture logs in build/.
- At the end of a work session, verify no assistant-created build/test processes remain.

## 7. Canonical handoff files

- docs/AI_HANDOFF.md — self-contained continuation instructions.
- docs/WORKTREE_CHECKPOINT.md — private snapshot scope, verification baseline and preservation/publishing rules.
- docs/KNOWN_FAILURES.md — known gaps, unverified areas and open risks.
- docs/NEXT.md — immediate next engineering task.
- docs/BACKEND_OPEN_TASKS.md — prioritized long-term backlog.
The previously documented Desktop board/workspace paths are currently absent on THINKCOCO. Do not recreate them silently. Use the canonical repo docs above as the active handoff until the user explicitly restores or requests that workspace.
