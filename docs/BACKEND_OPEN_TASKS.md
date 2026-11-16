# Black Engine — active engineering backlog

**Snapshot:** 2026-11-16
**Authority:** this is the only active cross-project task ledger. Current implementation and verification are in CURRENT_STATUS.md; strategic acceptance gates are in MASTER_PLAN.md and research/BLACK_MESH_VISION.md.

## Backlog rules

- Order by dependency and risk, not excitement.
- A task moves to done only when acceptance evidence exists; code presence alone is not enough.
- Every performance task needs a paired/comparable baseline. Absolute timings are not a win.
- Keep RHI capabilities distinct from Frame Graph capabilities.
- Do not create another dated task list or numbered handoff. Update this file and NEXT.md.

## P0 — GPU-resident multi-resolution LOD traversal

**Goal:** connect the newly built persistent multi-resolution LOD atlas to the renderer's compacted GPU visibility path. The CPU renderer-owned LOD runtime remains the correctness oracle and fallback.

1. Define explicit CPU/GPU record layouts for nodes, roots, child links, coarse cluster ranges, bounds and cumulative geometric error. Add size/alignment/offset assertions and shader-layout tests.
2. Upload the atlas once per mesh/source lifetime. Define cache identity, invalidation, ownership, device-loss handling, staging, fence-safe retirement and memory accounting.
3. Implement GPU projected-error traversal: choose a node's coarse representation when acceptable, otherwise enqueue its finer children. Define multi-view policy and hysteresis/temporal state ownership.
4. Compact selected render clusters and feed the existing GPU visible-frontier/culling/count-buffer indirect submission without rebuilding a merged CPU MeshData each frame.
5. Preserve explicit per-level and total capacity limits, overflow flags, conservative fallback, zero-work behavior and all-visible worst cases.
6. Validate source coverage and selected representation against the CPU BlackMeshLodRuntime oracle. No missing or duplicated source regions; no false-negative visible geometry; tested mixed-depth boundaries remain crack-free.
7. Verify D3D12 and Vulkan across camera movement, transforms, multiple objects/views, scene mutation, repeated frames, device recovery and presented pixels.
8. Measure upload bytes/time, atlas resident bytes, nodes visited, selected clusters, dispatch/draw counts, GPU time and CPU time. Compare the complete path against the current CPU-selected-mesh path.

**Acceptance:** a loaded asset can change LOD entirely from GPU-resident hierarchy data in the renderer, with CPU-oracle coverage, conservative visibility, no silent overflow, stable transitions, D3D12/Vulkan hardware verification and paired end-to-end performance/memory evidence. The current synthetic atlas builder alone does not close this task.

## P1 — production-safe mixed-LOD transitions and attributes

1. Extend the straight/collinear T-junction stitcher to curved and non-planar boundaries.
2. Handle multi-patch corners, more than two neighboring resolutions, holes/open boundaries and differing boundary vertex distributions.
3. Define preservation/interpolation for normals, tangents, UVs, vertex colors, material IDs, skin weights and future deformation data.
4. Choose and document topology stitching, morphing, skirts or a hybrid; validate temporal stability and prevent cracks/popping.
5. Add adversarial fixtures: sliver triangles, near-coincident edges, quantized coordinates, reversed winding, non-manifold input, attribute discontinuities and degenerate patches.

**Acceptance:** deterministic transactional results, compatible boundary coverage, no cracks/T-junctions under camera motion, declared attribute/material semantics, Debug/Release and both modern native renderer backends.

## P2 — robust base-ingestion clustering

1. Keep Morton clustering as the verified fallback.
2. Improve bounded edge-connected growth and tail rebalancing so base clusters are not tiny, skinny, disconnected or unsimplifiable.
3. Measure compactness, adjacency, bounds, simplification acceptance, error, build time and memory—not triangle count alone.
4. Test disconnected components, thin structures, non-manifold edges, high valence, open boundaries and pathological topology across a representative asset corpus.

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

1. Define a versioned Black-Mesh .bsx payload: source/cluster data, multi-resolution hierarchy, bounds, geometric error, ancestry/neighbor data, material references and validation.
2. Implement import/preprocessing and deterministic content validation.
3. Design page/cluster residency with measured budgets, priorities, prefetch, eviction, IO/decompression, device loss and recovery.
4. Track committed/placed/heap bytes and process VRAM separately; include staging, descriptors, metadata, transient targets and CPU shadow data.
5. Build a repeatable 10M+ source-triangle scene with zero manual LODs; measure frame/GPU time, preprocessing, memory, image quality, pop/crack behavior and scale.

**Acceptance:** reproducible end-to-end asset → resident clusters → GPU LOD/frontier → visibility → raster/material resolve → final pixels, without hidden manual setup.

## Cross-cutting engine and backend tasks

### RHI and shader system

- **Implemented and tested on D3D12/Vulkan:** direct and GPU-generated indirect dispatch; storage-buffer binding/state; fixed-count and count-buffer indexed-indirect draw; explicit transitions/copies/readback.
- Generalize Vulkan's registered canonical-SPIR-V mechanism into a controlled first-party module registry/build pipeline; arbitrary runtime source ingestion is not supported.
- Harden device removal/loss, command allocation failures, fence retirement, descriptor exhaustion, stale handles, buffer range/alignment and invalid state transitions.
- Keep lower-tier backends on honest direct-rendering paths when native capability is unsupported.

### Frame Graph

- **Current v0.3 is texture-only.** Compute/storage/indirect work records directly through RHI.
- Draft/review v0.4 buffer resources, read/write declarations, buffer hazards, state transitions, compute-pass semantics and alias/lifetime rules before implementation.
- Add graph-level compute scheduling only after RHI contracts and failure/lifetime semantics are stable.
- Measure pass setup/barrier costs and real alias savings; current renderer graph has one transient color image and no measured intra-frame VRAM saving.

### Backend support and verification

- OpenGL ES implementation and Android/EGL device validation remain open.
- Extend older API/version testing and browser automation where practical; report reduced paths accurately.
- Intel Vulkan-iGPU RHI test remains disabled. Re-enable only after the cause is isolated and a passing device/driver run is recorded.
- Resolve environment-variable deprecation warnings and D3D9 parameter/conversion warnings without changing failure behavior.

## Completed and verified

- [x] Spike A deterministic lossless clusters and conservative bounds.
- [x] Spike B deterministic conservative hierarchy and transactional build publication.
- [x] Formal Spike C D3D12/Vulkan GPU compacted visible-frontier traversal.
- [x] GPU-generated indirect dispatch dimensions and capacity-checked frontier buffers.
- [x] Compacted visible cluster commands and GPU count-buffer indexed-indirect draw.
- [x] RHI indirect-dispatch binding-state validation and canonical Vulkan shader regression test.
- [x] CPU simplification and separate conservative geometric-error estimator.
- [x] Parent representations, whole-mesh LOD chain and recursive spatial parent levels.
- [x] Original-triangle ancestry, spatial neighbors, CPU frontier selection and 2:1 balancing.
- [x] Straight/collinear mixed-LOD seam stitcher and selected-frontier merge.
- [x] Renderer-owned per-entity CPU LOD runtime with camera-driven selection/hysteresis.
- [x] Selected-geometry upload only when the runtime frontier changes.
- [x] CPU-selected LOD → D3D12/Vulkan GPU culling/indirect renderer integration and CPU oracle checks.
- [x] Persistent GPU LOD atlas builder with deterministic, transactional validation (new handoff source; not yet renderer-integrated).
- [x] Full Debug and Release solution builds; each 39 CTest registered, 38 enabled passed, zero failed, one Intel Vulkan-iGPU disabled.

## Evidence pointers

- CURRENT_STATUS.md — latest truthful implementation/verification snapshot.
- NEXT.md — exact continuation steps for GPU-resident multi-resolution LOD traversal.
- ../research/BLACK_MESH_FINDINGS.md — consolidated architecture and measurement interpretation.
- ../research/20-black-mesh-continuous-lod.md — CPU LOD algorithms, atlas builder and remaining gates.
- ../research/black-mesh-spike-d-gpu-driven-culling.md — GPU implementation detail under historical filename.
- benchmarks/README.md — raw benchmark files and methodology.
