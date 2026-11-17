# Black-Mesh — known gaps, risks and unverified areas (2026-11-17)

This document separates known failing tests from missing production capabilities and areas not yet verified.

## 1. Known failing tests

At the latest recorded verification:
- Focused Black-Mesh Debug suite: 17/17 passed.
- Full Debug verification: 41/41 enabled tests passed (two atlas tests run directly; remaining suite 39/39).
- Full Release verification: 41/41 enabled tests passed (two atlas tests run directly; remaining suite 39/39).
- One Intel Vulkan-iGPU test was disabled in each full run; disabled is not pass.
- Latest recursive spatial LOD direct Debug test passed after timing instrumentation.

No currently known failing Black-Mesh test is recorded. This does not imply all edge cases or production workloads have been tested.

## 2. Recursive preprocessing performance

The former 24,444 ms historical Debug terrain-build concern is no longer representative of the current binary. For the current 64x64 / 7,938-triangle fixture, a fresh rebuilt profiled pre-pass baseline was 6,459 ms Debug. After the retained optimization chain, three Debug runs are 2,961 / 2,891 / 3,324 ms (median 2,961 ms), while three Release runs are 291 / 328 / 282 ms (median 291 ms).

The output remains 4,210 triangles at the first parent level, 11 identity patches and 70 reduced patches with exact ancestry and cumulative fixture error 3.02475. The current implementation uses deterministic BVH pruning for exact point-to-mesh error queries, caches parent boundary edges for seam validation, and avoids rebuilding the full vertex-link graph after the simplifier's initial manifold validation when subsequent accepted interior collapses satisfy the link condition and preserve boundaries.

Representative ~250-triangle geometric-error queries fell from roughly 0.54-0.58 million point-triangle tests to about 18-20 thousand. Seam validation is now single-digit milliseconds across the terrain levels. Remaining preprocessing work is a secondary target focused on parent/QEM construction, conservative-error cost, memory, and much larger production-scale preprocessing. The 64x64 fixture remains far smaller than the future 10M+ acceptance workload.
## 3. GPU LOD correctness risks requiring further adversarial coverage

Verified in the first P0-B hardening pass on both D3D12 and Vulkan:
- empty-scene zero-work behavior;
- deep hierarchy with a single coarsest root;
- all-fine, all-coarse and genuine mixed-depth frontiers;
- exact valid-hierarchy frontier-capacity invariants;
- malformed root/child/coarse-cluster records rejected by CPU validation;
- repeated-camera-frame stability;
- two simultaneous GPU LOD entities;
- live removal of one/all atlas entities and post-retirement re-add/rebuild;
- leaf compacted-payload/cluster/output capacity checks, malformed-count/ID fail-closed behavior, and bounded indirect draw reservation;
- 1,024-triangle larger-capacity exact-set selection stress with duplicate/omission detection;
- pathological translation/non-uniform/reflected/large-scale transform sequences plus zero-scale fail-closed recovery;
- GPU record layout/packed mapping/frontier-capacity invariants;
- D3D12/Vulkan shader parity and generated SPIR-V source-provenance verification.

The multi-entity test exposed and fixed a real timestamp ownership bug: IndirectDraw GPU timing was opened once per atlas instead of once per frame, causing the second atlas to fail on both modern backends.

Still open or not stress-proven:
- true OS/driver device destruction and full device/resource recreation (deterministic post-submit injected-failure recovery and fence-tagged retirement are now hardware-verified on D3D12/Vulkan);
- production-scale multi-view/projected-error stress (the renderer policy itself is now explicit and hardware-verified: primary raster view + up to three auxiliary LOD-only views, with maximum projected error across views);
- production-scale memory/residency behavior and bounded cache eviction beyond the current shared-payload fixtures; immutable same-mesh GPU payloads and CPU topology/oracle mirrors are shared, but production-scale budgets are not yet proven.

The current focused D3D12/Vulkan fixtures pass, but production-scale coverage is not complete.

## 4. Geometry and asset-system gaps

- Position+color remains the renderer vertex ABI, with backward-compatible sidecar normals, tangents, UV0 and per-triangle material IDs now validated and propagated through clustering, QEM simplification and compatible seam stitching. Production material resolve plus deformation/skinning semantics remain incomplete.
- Seam repair supports bounded curved/non-planar fine-boundary morphing, two-seam multi-patch corners in both seam orders, reversed triangle winding, near-coincident canonicalization and a simple manifold inner-hole loop. Non-manifold edges and ambiguous branching boundaries are rejected transactionally. Compatible normal/tangent/UV0/material seams are now handled transactionally. Complex/multiple holes, broader multi-neighbor topology, deformation/skinning seams and representative real-asset coverage remain open.
- QEM is a bounded prototype, not a production offline simplifier.
- Conservative geometric-error evaluation has bounded sampling/subdivision and requires broader adversarial validation.
- Connected-cluster tiny-tail quality is improved by balancing the final ≤3 groups of each region-aware component, with the representative terrain unchanged. Broader compactness/skinny-cluster quality and a representative asset corpus remain open.
- No versioned Black-Mesh asset payload/import pipeline is complete.
- No virtualized page residency, asynchronous IO/decompression, prefetch, eviction or complete VRAM budget policy is complete.

## 5. Visibility/rendering gaps

- HZB occlusion is not complete.
- Visibility-buffer rasterization and material resolve are not complete.
- General multi-material/multi-mesh submission and production shading integration remain open.
- Thin geometry, alpha/displacement behavior, temporal flicker and overdraw require broader image-quality validation.

## 6. Scalability and comparative claims

- The 64x64 terrain fixture is a regression/performance test, not a 10M-triangle acceptance scene.
- Existing GPU hierarchy fanout measurements are historical absolute timings, not a paired end-to-end speedup.
- No equivalent-workload Unreal Nanite comparison has established parity or superiority.
- No measured production VRAM saving or production readiness claim is supported.

## 7. Backend caveats

- D3D12 and Vulkan are the verified GPU compute/storage/indirect paths.
- The Intel Vulkan-iGPU test is disabled and remains unverified.
- Vulkan shader ingestion is based on registered canonical source/build-time SPIR-V modules; general arbitrary runtime shader compilation is not implemented.
- OpenGL ES implementation and Android/EGL validation remain open.
- Older/browser backends have reduced feature paths and must not be described as supporting the same GPU LOD pipeline.
