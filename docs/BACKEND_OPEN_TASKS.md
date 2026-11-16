# Black Engine — active engineering backlog

**Snapshot:** 2026-11-16
**Authority:** this is the only active cross-project task ledger. Completed implementation and verification are summarized in CURRENT_STATUS.md; strategic acceptance gates are in MASTER_PLAN.md. Historical measurement details remain preserved in archive/ledgers/ and raw benchmark captures.

## Backlog rules

- Order is by dependency and risk, not by how exciting a feature sounds.
- A task moves to **done** only when its acceptance evidence exists. Code presence alone is not enough.
- Every performance task needs a paired or otherwise comparable baseline. Do not call absolute numbers a win.
- Keep RHI capabilities distinct from Frame Graph capabilities.
- Do not add a second dated task list or another numbered handoff. Update this file and NEXT.md.

## P0 — make continuous LOD an engine-owned capability

**Goal:** move the current CPU reference frontier out of isolated fixture/test orchestration and into the real renderer/scene lifecycle.

1. Define the runtime ownership contract: who owns hierarchy, per-view selection state, hysteresis history, transform scale, and invalidation when mesh/scene/camera changes.
2. Feed the actual camera projection, viewport, near plane, object transform and bounds into the existing projected-error estimator. Prove the units and conservative world-space error conversion at large/small/non-uniform scales.
3. Let the renderer select a frontier per view (or define explicit shared-view policy), balance adjacent group levels, apply seam transitions transactionally, and submit the selected result without rebuilding unnecessary CPU topology each frame.
4. Cache/precompute parent levels and ancestry; measure selection, stitching, allocation, upload and render separately.
5. Verify camera motion, refine/coarsen hysteresis, view changes, multiple objects, scene mutation, device loss/recovery, and repeated frames.
6. Preserve all source attributes required by the chosen product contract or explicitly block unsupported asset classes.

**Acceptance:** a real loaded scene changes LOD from camera motion without manual LOD assignment; no missing triangles/cracks at tested transitions; stable hysteresis; CPU reference/coverage checks; D3D12 and Vulkan renderer verification; timings and memory recorded. A synthetic 256-triangle fixture alone does not close this task.

## P1 — make mixed-LOD transitions production-safe

1. Extend the current straight/collinear T-junction stitcher to curved and non-planar boundaries.
2. Handle multi-patch corners, more than two neighboring resolutions, and groups with different boundary vertex distributions.
3. Define how normals, tangents, UVs, vertex colors, material IDs, skin weights and future deformation data are preserved/interpolated.
4. Specify whether transition quality is achieved by topology stitching, morphing, skirts, or a hybrid; validate temporal stability and avoid overdraw/cracks.
5. Build adversarial fixtures: sliver triangles, nearly coincident edges, quantized coordinates, reversed winding, non-manifold input, attribute discontinuities and degenerate patches.

**Acceptance:** deterministic, transactional result; exact compatible boundary coverage; no cracks/T-junctions under camera movement; attribute continuity according to declared material/normal seams; Debug/Release and both native renderer backends.

## P2 — replace fragile base-ingestion clustering

1. Retain Morton clustering as the verified fallback.
2. Improve bounded edge-connected cluster growth and tail rebalancing so the base level does not produce tiny, skinny, disconnected or unsimplifiable regions.
3. Measure cluster compactness, adjacency, bounds, simplification acceptance, error, build time and memory—not triangle count alone.
4. Test arbitrary production meshes, disconnected components, thin structures, non-manifold edges, high valence, open boundaries, and pathological topology.

**Acceptance:** deterministic connected partitions within cluster caps, no lost/duplicated source triangles, bounded cluster tails and better parent-group simplification success across a representative asset corpus. Do not replace Morton fallback until this is demonstrated.

## P3 — GPU traversal that avoids rejected branches

The current level-synchronous GPU path dispatches every node in every depth. It is correct as a reference GPU visibility path but still performs work for descendants of rejected parents.

1. Design a visible-frontier representation with explicit capacity/overflow behavior.
2. Add GPU visible-node/visible-leaf compaction and a GPU-generated count or indirect-dispatch/draw argument path.
3. Define synchronization and buffer states in RHI first; integrate Frame Graph buffer resources only under an approved contract change.
4. Compare breadth/depth scheduling, fanout, atomic reservation strategies and compaction costs on multiple scenes.
5. Validate no false negatives, capacity overflow, zero-work scenes, worst-case all-visible scenes, transforms, repeat frames, and device recovery.

**Acceptance:** identical/conservative visibility against CPU oracles; no silent overflow; fewer dispatched nodes/leaf tests for sparse visibility; repeatable paired GPU timings demonstrating improvement against the current level-synchronous baseline. Do not claim a win from compute-only timing while omitting indirect/compaction cost.

## P4 — occlusion, visibility raster and material resolve

1. HZB: specify depth convention, reversed/forward-Z, conservative reduction, camera cuts, dynamic occluders, temporal invalidation and precision margins. Current HZB material is design/research, not implementation.
2. Visibility buffer: define visibility payload, triangle/cluster identity, barycentric reconstruction, derivative handling and invalid-ID behavior.
3. Software raster: investigate primitive-size classification, binning, coverage/raster correctness and GPU scheduling under Article Zero.
4. Material resolve: begin with one documented material model, then add general material IDs/metadata and texture access.
5. Validate edges, thin geometry, alpha/displacement exclusions, overdraw, temporal flicker and image quality against a reference renderer.

**Acceptance:** reference-image quality and correctness across stress assets, with measured GPU/VRAM cost. A visibility buffer is a bandwidth architecture, not a feature checkbox.

## P5 — asset streaming, residency and 10M acceptance scene

1. Define a Black-Mesh .bsx payload: cluster data, hierarchy, parent representations, bounds, geometric error, ancestry/neighbor data, material references, versioning and validation.
2. Implement import/preprocessing and deterministic content validation.
3. Design page/cluster residency with a measured budget, priorities, prefetch, eviction, IO/decompression, device loss and recovery semantics.
4. Track actual committed/placed/heap bytes and process VRAM separately; include staging, descriptors, metadata, transient targets, and CPU shadow data.
5. Build a repeatable 10M+ source-triangle scene with zero manual LODs; measure frame time, GPU time, CPU preprocessing, memory, image quality, pop/crack behavior, and scale.

**Acceptance:** a reproducible end-to-end asset → resident clusters → LOD/frontier → GPU visibility → final pixel workflow, with no hidden manual setup and transparent metrics.

## Cross-cutting engine and backend tasks

### RHI and shader system

- **Done in RHI v2.2:** direct and GPU-generated indirect dispatch; storage-buffer binding/state; fixed-count indexed-indirect draw; explicit transitions/copies/readback on D3D12/Vulkan.
- Generalize Vulkan's registered canonical-SPIR-V shader mechanism into a controlled first-party module registry/build pipeline; retain Article Zero and deterministic module identity. Arbitrary runtime source ingestion is not yet supported on Vulkan.
- Harden device removal/loss, command allocation failures, fence retirement, descriptor exhaustion, stale handles, buffer range/alignment and invalid state transitions.
- Keep lower-tier backends on honest direct-rendering paths when a requested native capability is unsupported.

### Frame Graph

- **Current v0.3 is texture-only.** Compute/storage/indirect work currently records directly through RHI.
- Draft and review v0.4 buffer resources, read/write declarations, buffer hazards, state transitions, compute-pass semantics and alias/lifetime rules before implementation.
- Add graph-level compute scheduling only after RHI contracts and failure/lifetime semantics are stable.
- Measure pass setup/barrier costs and real alias savings; current renderer scene graph has a single transient color image and no measured intra-frame saving.

### Backend support and verification

- OpenGL ES implementation and Android/EGL device validation remain open.
- Extend older API/version testing and browser automation where practical; report each reduced path accurately.
- The Intel Vulkan-iGPU RHI test remains disabled. Re-enable only after the cause is isolated and a passing device/driver run is recorded.
- Resolve existing compiler warnings in D3D9 parameter/conversion sites and Windows environment-variable access without changing failure behavior.

## Completed and verified in this snapshot

- [x] Spike A deterministic lossless clusters and cluster bounds.
- [x] Spike B deterministic conservative hierarchy plus transactional build publication.
- [x] Formal Spike C D3D12/Vulkan level-synchronous hierarchy culling and fixed-count indexed-indirect draw.
- [x] GPU-generated indirect dispatch on D3D12/Vulkan; binding-state validation and canonical Vulkan shader regression test.
- [x] CPU simplification and separate conservative geometric-error estimator.
- [x] Parent representations and whole-mesh LOD-chain fixture.
- [x] Recursive spatial parent levels and original-triangle ancestry.
- [x] Spatial neighbor graph, CPU mixed-LOD frontier, 2:1 balancing and straight-seam stitcher.
- [x] Selected CPU frontier → renderer-ingestible MeshData and D3D12 vertical slice.
- [x] Full Debug and Release build; 36/36 enabled CTest cases in each configuration (37 registered; Intel Vulkan-iGPU disabled).

## Evidence pointers

- CURRENT_STATUS.md — latest truthful state, test snapshot, and known limits.
- ../research/BLACK_MESH_FINDINGS.md — consolidated technical findings and benchmark interpretation.
- ../research/20-black-mesh-continuous-lod.md — CPU LOD algorithms, fixtures and remaining gates.
- ../research/black-mesh-spike-d-gpu-driven-culling.md — GPU implementation detail under its historical filename.
- benchmarks/README.md — raw benchmark files and methodology.
