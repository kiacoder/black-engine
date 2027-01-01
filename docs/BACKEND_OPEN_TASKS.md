# Black-Mesh — separate engineering backlog (not the whole-engine next task)

**Roadmap consolidation (2026-12-30):** [Black Forge](BLACK_FORGE_TASK_ROADMAP.md) is the unified development task inventory. This document retains detailed scope, original IDs and dated evidence; reconcile task status in the Forge. [Bug Towers](PUBLIC_ISSUES.md) remains separate.

**31 December CPU hardening:** [packed source-triangle coverage](BLACK_ENGINE_CORE_TRIANGLE_COVERAGE_2026-12-31.md) and the [CPU culling result contract](CURRENT_STATUS.md#31-december-2026---black-mesh-cpu-culling-result-contract) have scoped local acceptance evidence. The live register retains the broader hierarchy/GPU and streamed-PBR qualification gaps.

## Dated audit boundary (2026-12-25)

This was the separate subsystem backlog. At the 25 December checkpoint, 35 GPU and 44 Core records remained active, with historical BE-001 pending; these are not live counts. For current task priority use [Black Forge](BLACK_FORGE_TASK_ROADMAP.md), [Bug Towers](PUBLIC_ISSUES.md) and [NEXT](NEXT.md); the [24–25 December retrospective](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md) records that checkpoint. Retained old task lists and approvals below are snapshots, not current instructions or evidence of release readiness.

## Public preview status (2026-12-08)

The v4 preview is public, but backend support remains scoped by the capability contract and verified tests. [Public preview guide](PUBLIC_PREVIEW.md).

## Historical checkpoint — 2026-11-29

**Historical Project Horizon demo checkpoint v0.32:** Horizon 2,226,166 triangles, 1,310,304 actual Black Mesh source triangles/20,474 clusters across high-density mountains, valley and rocks. Native full-source clustered path exact to ordinary raster in both APIs; optional prepared shadow envelope 61,240,791->23,844,421 submitted triangles, exact HDR/LDR in close fixture. Not streamed LOD; timings pending. [Findings](PROJECT_HORIZON_FINDINGS.md).

At that checkpoint, S38 lossless native PBR cluster adapter is verified but full-source. S39 cluster-order representation, conservative camera/light selection, then native persistent PBR page streams and GPU frontier. Ordinary shadow envelope is a separate opt-in optimization, not streamed Black Mesh LOD. Subsequent December 31 opt-in native base-page PBR raster now has actual software WARP and native NVIDIA Vulkan full-source parity for textured and normal-mapped lossless leaves, with retained ordinary shadow/fallback geometry. The subsequent opt-in CPU two-frontier preview selects complete root or base PBR raster per owner, with exact WARP root/leaf HDR oracles and hysteresis. Both native root backends subsequently returned exit 0. A further opt-in certified CPU mixed frontier now passes exact WARP mixed/intermediate/base HDR oracles with retained full-source fallback and shadow geometry. Both physical D3D12 and Vulkan passed the mixed oracle; Vulkan repeat at a1ab499 followed an earlier utilization deferral. An isolated canonical offline compute prototype selects complete certified cluster membership with exact CPU-projected integer error keys on verified WARP and physical NVIDIA Vulkan/D3D12, 21 cases/819 flags per adapter. An opt-in native Renderer now consumes exact current asynchronous GPU membership results and falls back to CPU on stale/pending/rejected results; Exact HDR oracles, replacement and clear passed WARP and native RTX Vulkan/D3D12 at de64d42. Isolated same-submission page-local indirect argument generation is now verified on WARP and physical RTX Vulkan/D3D12 (six cases, 1,170 exact words each; complete base fallback). A subsequent default-off native Renderer option, nativeBlackMeshGpuResidentMaskRasterV1, retains the CPU projection/hysteresis mirror and admits the complete candidate-page set only within the existing CPU/GPU budgets. With all pages resident, host-validated immutable page-local slots feed actual GPU membership and indirect argument masking in the main frame command list, then the native PBR draw consumes those arguments without membership or argument readback. The mask path reports submitted slots, not measured selected triangle/cluster counts; no FPS, VRAM or upload-wait reduction is claimed. On verified software WARP, actual normal-mapped PBR matches 9,216 exact HDR pixels per independent geometry oracle (186 mixed, 208 intermediate and 256 refined triangles in the oracle geometry); same-frame changed view, restore, refine, in-flight replacement, over-budget complete fallback, budget recovery and clear passed. Strict new-and-existing WARP gate 6/6, no skips. Physical RTX 4060 qualification initially deferred while busy, then passed native Vulkan and D3D12 with identical exact oracles and explicit exit 0; two 0% idle samples before each test, sampled Vulkan 54.19-55.97 C and D3D12 54.82-58.58 C (not peak). Retained ordinary shadow/full-source fallback, CPU-projected keys, adaptive residency and source retirement remain separate. A subsequent immutable resident-mask reuse optimization retains exact current scene identity/revisions, CPU-projected input and full page-local slot permutation. Current physical page handles are reacquired every frame; identical submitted masks can be read again in queue order without mutating GPU buffers. Changed input, ownership, budget or residency retires the old mask and either dispatches a new one or falls back; most recent use fence protects each reused allocation. In verified WARP, six consecutive unchanged rendered frames reused one query, zero additional membership+mask dispatch pairs, with 9,216 exact HDR pixels per frame; changed views dispatched fresh in the same frame. In-flight reuse then replacement, insufficient-budget fallback/recovery and clear also passed. Strict WARP 6/6, no failures or skips. Physical RTX 4060 Vulkan and D3D12 then passed the identical six-frame reuse and exact HDR oracles with explicit exit 0; sampled 55.68-56.83 C (Vulkan) and 63.17-66.79 C (D3D12), not peak. This is a dispatch/reuse count, not an FPS or measured memory-savings claim. GPU projection, fully GPU-driven page admission, broader mixed-profile qualification, shadow/geometry agreement, adaptive residency and source retirement remain open; see BE-046 and current status. [S38](BLACK_ENGINE_PR005S38_NATIVE_CLUSTER_RASTER.md) · [Current status](CURRENT_STATUS.md) · [Next](NEXT.md).

---

## Historical material (retained; not current status)

**November 23 scope.** This backlog covered Black-Mesh 1.x after the static milestone. The registry then had 81 tests, including one disabled test. The H3.6A.1 prototype failed visual review. Follow the [weather decision](BLACK_HORIZON_MODULAR_WEATHER_ARCHITECTURE.md) for subsequent implementations and [known failures](KNOWN_FAILURES.md) for the unresolved Intel D3D12 issue.

**Snapshot:** 2026-11-17
**Scope:** Black-Mesh only. Whole-engine completion is outside this task. Black-Mesh 1.0 is static-mesh focused; foliage/trees are deferred.
**Current implementation:** see docs/CURRENT_STATUS.md.
**AI continuation:** see docs/AI_HANDOFF.md and docs/NEXT.md.
**Repository state:** live Git status is authoritative. Earlier private-snapshot approval is historical; **no new commit, push or publication is authorized by this doc**.

## Backlog rules

- Order by dependency and risk, not excitement.
- A task moves to done only when acceptance evidence exists; code presence alone is not enough.
- Every performance task needs a paired/comparable baseline. Absolute timings are not a win.
- Keep RHI capabilities distinct from Frame Graph capabilities.
- Preserve all work; no destructive Git cleanup. **No new commit, push or visibility change without explicit user approval.**
- Use serial builds/tests and hidden windows where possible; clean up assistant-created test processes immediately.

## P0 — recursive spatial LOD performance and GPU LOD hardening

**Status:** baseline GPU multi-resolution LOD traversal is integrated into the renderer and passes focused D3D12/Vulkan tests. The remaining P0 work is production hardening and performance.

### P0-A — profile and optimize recursive hierarchy construction — CURRENT ACCEPTANCE GATE COMPLETE

The 64x64 terrain fixture has 7,938 source triangles. The current connected-clustering quality pass produces 4,088 triangles at its first parent level and validates exact ancestry. The earlier P0-A acceptance baseline was 4,210 triangles; current profiling still identifies parent/QEM construction and conservative geometric-error evaluation as important preprocessing costs.

Retained optimization chain:
1. Deterministic triangle BVH/AABB pruning for exact nearest-surface geometric-error queries; sampling positions and exact triangle-distance math are unchanged.
2. Parent boundary-edge caching so seam validation does not rebuild an edge map for every shared edge.
3. Full manifold vertex-link validation on simplifier entry, followed by cheaper topology rebuilds after accepted interior collapses that satisfy the link condition; open-boundary vertices remain protected.
4. Benchmark-and-revert discipline: unordered topology containers were neutral and naive parallel parent builds regressed performance, so both were removed.
5. Preserve deterministic geometry, ancestry, seam behavior and conservative error output.

Identical-fixture timings:
- fresh rebuilt profiled Debug baseline before the retained pass: 6,459 ms
- current Debug: 2,961 / 2,891 / 3,324 ms; median **2,961 ms**
- current Release: 291 / 328 / 282 ms; median **291 ms**
- current profiled Debug: ~3,054 ms, about **52.7% lower** than the 6,459 ms profiled baseline
- historical P0-A optimization output was unchanged at that stage: 7,938 -> 4,210 triangles, 11 identity patches, 70 reduced patches, cumulative fixture error 3.02475. A later accepted clustering-quality change intentionally moved the current baseline to 4,088 / 3 identity / 73 reduced.

Verification on latest combined source: full Debug 40/40 enabled passed; full Release 40/40 enabled passed; one Intel Vulkan-iGPU test remains disabled. git diff --check passes.

**Acceptance:** met for the current P0-A gate. Additional preprocessing optimization now requires larger representative assets, peak-memory accounting and production-scale profiling; it does not block P0-B.
### P0-B — GPU LOD traversal and renderer hardening — FIRST HARDENING CHECKPOINT COMPLETE

Verified on D3D12 and Vulkan:
1. CPU validator rejects malformed roots, duplicate roots, invalid coarse-cluster references, invalid base children and self-referential node links.
2. Full-descent node/base-cluster counts prove the valid hierarchy fits exact next-frontier/selection capacities.
3. Renderer covers empty scenes, deep single-root trees, all-fine, all-coarse and independently located genuine mixed-depth frontiers.
4. Repeated camera frames preserve exact selection without atlas rebuild/transform refresh.
5. Two simultaneous LOD entities validate independently; live removal of one/all entities and post-retirement re-add/rebuild pass.
6. The pass exposed and fixed a real bug: IndirectDraw GPU timestamp scope was opened per atlas, causing the second atlas in a frame to fail on both backends. Timing is now frame-wide around the full atlas draw loop.
7. The exact-set CPU mirror remains enabled in these tests and catches duplicate/omitted cluster selections and source-coverage loss.
8. Leaf emission now receives explicit compacted-payload, cluster-record and draw capacities; malformed counts/IDs fail closed and bounded atomic reservation prevents draw-count/indirect-output overflow. D3D12 adversarial hardware tests and D3D12/Vulkan focused/full regression pass.

Additional verified P0-B coverage now includes a 1,024-source-triangle exact-capacity selection stress with duplicate/omission oracle checks, pathological transform/bounds sequences with degenerate fail-closed recovery, explicit GPU record layout/mapping invariants, and a generated-SPIR-V source-provenance parity test.

Remaining P0-B production-scale concerns:
- true OS/driver device destruction and full device/resource recreation (deterministic post-submit injected failure is already verified);
- production-scale multi-view/projected-error and memory/residency stress (the policy itself is already implemented and hardware-verified).

Latest evidence: validation-on and production-mode D3D12/Vulkan atlas tests pass; BSX preprocessed GPU-hierarchy round-trip/semantic-corruption tests pass; full Debug and Release each **45/45 enabled passed out of 46 registered tests**, with one Intel Vulkan-iGPU test
disabled.

**Acceptance status:** first hardening checkpoint met; production-scale/failure-injection acceptance remains open.

### P0-C — reduce steady-state memory and work

1. [partially complete] Share immutable atlas data safely across entities using a stable asset identity: GPU geometry/child refs and immutable CPU node/cluster records, child refs, triangle counts and CSR ancestry now share by exact `MeshData` ownership.
2. [complete for current atlas design] Keep per-instance transforms and compact world bounds separate from immutable local geometry/topology.
3. [complete for current atlas design] Exact mutable GPU/readback/CPU atlas residency is instrumented and lifetime-tested. Normal runtime allocates no atlas readback buffer and performs no CPU-oracle/fence-wait validation unless `BLACK_ENGINE_VALIDATE_GPU_LOD=1`; dedicated D3D12/Vulkan tests cover both modes.
4. [partially complete] Current Release D3D12 1,024-triangle stress measurements: 112,504 B shared GPU, 41,296 B shared CPU, 35,256 B mutable GPU, 1,608 B readback and 24,704 B mutable CPU. Extend to larger imported assets, staging/transient memory, real descriptor allocator usage and actual residency budgets.
5. Add explicit cache invalidation, fence-safe retirement, device-loss recovery and bounded eviction behavior.

**Acceptance:** measured reduction in duplicate memory and per-frame CPU/GPU work with lifetime/device-loss tests.

## P1 — production-safe mixed-LOD transitions and attributes

1. [partially complete] Curved/non-planar seams now support a bounded fine-boundary polyline morph (default path stretch ≤1.25× coarse chord) while retaining exact shared edges after retriangulation; long detours and attribute conflicts fail transactionally.
2. [partially complete] A three-neighbor coarse triangle is verified across all three mixed-LOD edges and in reversed seam order; one connected coarse surface with two independent inner hole loops is verified; and an asymmetric 2/1/2/1 fine subdivision around one hole proves differing boundary distributions. Non-rectangular/complex open boundaries, larger representative neighbor sets, branching/non-manifold ambiguity and real-asset coverage remain open.
3. [partially complete] Normals, tangents, UV0 and per-triangle material IDs now have validated propagation through clustering, QEM and compatible seam stitching. Production material resolve plus skin weights/deformation semantics remain.
4. Choose and document topology stitching, morphing, skirts or a hybrid; validate temporal stability and prevent cracks/popping.
5. [partially complete] Adversarial seam fixtures now cover a ~20,000:1 sliver triangle outside the declared tolerance, large-origin quantized coordinates, near-coincident edges, reversed winding, non-manifold input, attribute discontinuities and exact zero-area rejection. Continue with representative real assets and more complex boundary distributions.

**Acceptance:** deterministic transactional results, compatible boundary coverage, no cracks/T-junctions under camera motion, declared attribute/material semantics, Debug/Release and both modern native renderer backends.

## P2 — robust base-ingestion clustering and simplification

1. Keep Morton clustering as a verified fallback.
2. [partially complete] Connected growth now uses residual-boundary seeding, compact connected-frontier rescoring and connectivity-preserving residual-island absorb/rebalance. A 35-triangle cap-16 chain retains balanced 12/12/11-class groups. A synthetic quality corpus now covers wavy terrain, a thin ribbon and a high-valence fan: minimum connected-cluster fills are 8/14/11 triangles at cap 16, average fills are ~95.8%/~97.1%/~91.0%, and connected clustering materially reduces duplicated vertices, shared-edge cuts and thin-ribbon bound inflation versus Morton. The current 7,938-triangle terrain hierarchy improves to 4,088 first-parent triangles with exact ancestry. Real imported-asset corpus coverage remains open.
3. Measure compactness, adjacency, bounds, simplification acceptance, error, build time and memory—not triangle count alone.
4. Test disconnected components, thin structures, non-manifold edges, high valence, open boundaries and pathological topology across a representative asset corpus.
5. Improve QEM quality and conservative error efficiency without conflating QEM cost with a geometric-error bound.

**Acceptance:** deterministic connected partitions within cluster caps, no lost/duplicated source triangles, bounded tails and better parent-group simplification success. Do not replace Morton fallback until demonstrated.

## P3 — production visibility, occlusion and raster pipeline

1. HZB: specify depth convention, forward/reversed-Z, conservative reduction, camera cuts, dynamic occluders, temporal invalidation and precision margins. Current depth is forward-Z (near 0, far 1, clear 1, LESS); a conservative HZB uses maximum-depth reduction.
2. Add sampled-texture compute bindings and required barriers before HZB implementation.
3. Visibility buffer: define payload, triangle/cluster identity, barycentric reconstruction, derivative handling and invalid-ID behavior.
4. Software raster: investigate primitive-size classification, binning, coverage correctness and scheduling.
5. Material resolve: begin with one documented material model, then add material IDs/metadata and texture access.
6. Validate edges, thin geometry, alpha/displacement exclusions, overdraw, temporal flicker and image quality against a reference renderer.

**Acceptance:** end-to-end reference-image quality and correctness across stress assets, with measured GPU/VRAM cost. Visibility buffer is an architecture, not a feature checkbox.

## P4 — asset pipeline, virtualized residency and 10M acceptance scene

1. [partially complete] BSX v2 preserves the 64-byte v1 base header and stores fixed-layout preprocessed GPU-LOD sections: clustered geometry and optional attributes, cluster records/source ancestry, flattened hierarchy nodes/children/coarse IDs, roots, base-cluster count and source-group provenance. Round-trip reconstruction is structurally exact and revalidated by ValidateGpuLodHierarchy; corrupt node semantics fail transactionally. Runtime-ready MeshData/GpuLodHierarchy reconstruction and direct D3D12/Vulkan renderer consumption are now
verified. Deterministic whole-cluster virtual page layout, pinned root fallback residency and bounded deterministic LRU CPU
eviction are verified. BSX v2 persists the validated page header/directory, flattened page-cluster IDs, cluster-to-page reverse mapping and
exact per-cluster byte accounting, and now also stores independently addressable page geometry payloads behind exact
absolute file ranges. Deterministic external import/preprocess tooling and asynchronous streaming remain open.
2. Implement import/preprocessing and deterministic content validation.
3. [partially complete] Deterministic whole-cluster page layout, pinned root fallback residency, request/commit states,
bounded deterministic LRU CPU eviction, persisted BSX v2 page topology and independently addressable page
payloads/file ranges are verified. Next integrate measured production budgets and priorities, asynchronous
random-access I/O/decompression/upload, GPU residency, prefetch, device loss and recovery.
4. Track committed/placed/heap bytes and process VRAM separately; include staging, descriptors, metadata, transient targets and CPU shadow data.
5. Build a repeatable 10M+ source-triangle scene with zero manual LODs; measure frame/GPU time, preprocessing, memory, image quality, pop/crack behavior and scale.

**Acceptance:** reproducible end-to-end asset → resident clusters → GPU LOD/frontier → visibility → raster/material resolve → final pixels, without hidden manual setup.

## P5 — fair Nanite comparison and optimization campaign

1. Define equivalent asset corpus, material/quality settings, camera paths, output resolution and hardware.
2. Include preprocessing and asset-size costs, not just runtime draw time.
3. Capture CPU submission, GPU compute/raster/frame time, nodes visited, selected/culled clusters, overdraw and resident/staging/transient memory.
4. Compare image quality: cracks, popping, thin-feature retention, silhouette, texture/material fidelity and temporal stability.
5. Warm up, repeat, report distributions and publish raw captures/methodology.
6. Pursue measurable advantages only after identifying bottlenecks and verifying correctness.

**Acceptance:** reproducible apples-to-apples evidence. Until then, do not claim Nanite parity or superiority.

## Cross-cutting engine and backend tasks

### RHI and shader system

- Implemented/tested on D3D12/Vulkan: direct and GPU-generated indirect dispatch; storage-buffer binding/state; fixed-count and count-buffer indexed-indirect draw; explicit transitions/copies/readback.
- Generalize Vulkan registered canonical-SPIR-V mechanism into a controlled first-party module registry/build pipeline; arbitrary runtime source ingestion is not supported.
- Harden device removal/loss, command allocation failures, fence retirement, descriptor exhaustion, stale handles, buffer range/alignment and invalid state transitions.
- Keep lower-tier backends on honest direct-rendering paths when native capability is unsupported.

### Frame Graph

- Frame Graph v0.3 remains texture-only.
- Compute/storage/indirect work records directly through RHI.
- Draft/review graph buffer resources, read/write declarations, buffer hazards, state transitions, compute-pass semantics and alias/lifetime rules before implementing graph-level scheduling.
- Do not claim graph-level compute/buffer support from low-level RHI support.

### Backend support and verification

- OpenGL ES implementation and Android/EGL device validation remain open.
- Intel Vulkan-iGPU RHI test remains disabled. Re-enable only after cause isolation and a passing device/driver run.
- Resolve environment-variable deprecation warnings and D3D9 parameter/conversion warnings without changing failure behavior.
- Older/browser backends have reduced feature paths; do not imply GPU LOD parity across all backends.

## Completed and verified foundation

- [x] Deterministic lossless source clusters and conservative bounds.
- [x] CPU reference hierarchy and conservative hierarchy bounds.
- [x] D3D12/Vulkan compacted-frontier GPU visibility.
- [x] GPU-generated indirect dispatch dimensions and capacity-checked frontiers.
- [x] GPU count-buffer indexed-indirect submission.
- [x] CPU simplification and separate conservative geometric-error estimator.
- [x] Parent representations, whole-mesh LOD chain and recursive spatial parent levels.
- [x] Original-triangle ancestry, spatial neighbors, CPU frontier selection and 2:1 balancing.
- [x] Straight/collinear mixed-LOD seam stitcher.
- [x] Renderer-owned CPU LOD runtime and selected-frontier upload optimization.
- [x] Persistent GPU LOD atlas builder and validation.
- [x] GPU LOD selection/traversal renderer integration on D3D12/Vulkan.
- [x] Local-space atlas geometry and transform-only compact bounds updates.
- [x] Focused Black-Mesh Debug tests: 17/17 pass.
- [x] Latest accepted test topology: 42 registered; 41 enabled tests pass with one Intel Vulkan-iGPU test disabled. Debug/Release milestone verification is maintained.

## Evidence pointers

- CURRENT_STATUS.md — latest implementation/verification snapshot.
- NEXT.md — immediate continuation point.
- AI_HANDOFF.md — self-contained AI-to-AI instructions.
- WORKTREE_CHECKPOINT.md — private snapshot scope and repository/publishing rules.
- KNOWN_FAILURES.md — gaps and unverified risks.
- ../research/BLACK_MESH_FINDINGS.md — architecture and measurement interpretation.
- ../research/20-black-mesh-continuous-lod.md — CPU LOD algorithms and transition research.
- benchmarks/README.md — raw benchmark files and methodology.

### Black-Mesh 70% streaming checkpoint

Independent raw page-buffer decode is complete and full-regression verified. The mapped BSX loader now delegates to the same caller-owned-byte decoder. Remaining streaming work is random-access file I/O, asynchronous request scheduling, residency commit integration, GPU staging/upload/page-table residency, prefetch, missing-page fallback, device-loss handling and production-scale budget/eviction behavior.
