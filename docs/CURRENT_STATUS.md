# Black Engine — current implementation status

**Snapshot:** 2026-11-16 (Windows / NVIDIA GeForce RTX 4060 Laptop GPU)
**Repository:** `C:\Users\kiacoder\black-engine`
**Branch:** `main`
**Latest committed Black-Mesh milestone:** `cbcf2fb` — avoid duplicate selected-LOD uploads
**Uncommitted handoff work:** GPU LOD atlas builder + CMake/test registration, plus this documentation refresh. See the final Git checkpoint below.

This is the single current implementation snapshot. Historical handoffs are under `docs/archive/handoffs/`; they are not current instructions. Product intent and acceptance criteria remain in `MASTER_PLAN.md` and `research/BLACK_MESH_VISION.md`.

## 1. Executive state

Black Engine is an open-source C++23 multi-backend engine foundation. Black-Mesh (virtualized geometry / Nanite-equivalent ambition) and Black-Horizon (dynamic global illumination) are strategic goals, not completed production systems.

Black-Mesh has advanced beyond the earlier level-synchronous culling prototype. The current tested foundation includes:

1. **Lossless source clusters and reference hierarchy:** deterministic Spike-A clusters and a conservative Spike-B tree.
2. **GPU compacted-frontier visibility:** D3D12/Vulkan traverse only the visible node frontier at each depth, compact visible leaves, generate indirect dispatch dimensions on the GPU, and submit a GPU count-buffer indexed-indirect draw.
3. **Renderer-owned continuous LOD runtime:** per-entity camera/view/projection-driven CPU selection with hysteresis, neighbor balancing and the current straight-boundary seam stage; changed selected geometry is uploaded only when the frontier changes.
4. **Persistent multi-resolution GPU LOD atlas builder:** combines base clusters and simplified parent representations into a validated hierarchy with roots, links, conservative bounds and cumulative geometric error. This is a CPU-side preparation/data structure today; it is not yet uploaded or traversed by the renderer as a multi-resolution GPU hierarchy.

This is a substantial engine foundation, **not a finished Black-Mesh system**. The renderer-owned LOD path still selects CPU geometry and feeds the selected mesh into the GPU culling pipeline. The new GPU LOD atlas is not yet consumed by renderer GPU traversal. Production asset ingestion, general attribute/material preservation, robust arbitrary seams, HZB occlusion, visibility-buffer rasterization/material resolve, virtualized residency/streaming, and the 10-million-triangle acceptance scene remain open. No Nanite parity, end-to-end speedup, or VRAM-saving claim is made.

## 2. Fresh verification snapshot

**Reference machine:** Windows, NVIDIA GeForce RTX 4060 Laptop GPU. Selected native integration tests also exercise Intel integrated graphics.

| Check | Debug | Release |
|---|---:|---:|
| Full solution build | Passed | Passed |
| CTest registered | 39 | 39 |
| Enabled tests | 38 | 38 |
| Passed | **38** | **38** |
| Failed | 0 | 0 |
| Disabled | 1 | 1 |
| CTest duration | 18.10 s | 7.99 s |

The disabled test is `rhi_vulkan_igpu`. It is deliberately disabled and is not a pass. D3D12 and Vulkan RHI tests and renderer GPU-culling integration tests pass on the RTX 4060. The test suite also covers the new GPU LOD atlas builder.

The full Debug and Release solution builds were freshly run serially (`--parallel 1`) and both exited successfully. The full Debug and Release CTest suites were run serially (`-j 1`) and each reported 38/38 enabled tests passed, zero failures, one disabled.

### Focused GPU LOD atlas test

Debug and Release both report:

- 9 hierarchy nodes, 1 root;
- 16 lossless base clusters;
- 22 simplified parent clusters (38 total atlas clusters);
- 8 parent/child group links.

The test checks deterministic rebuild, root/child topology, conservative bounds, monotonic cumulative error, exact base-cluster and source-triangle ownership, parent-cluster ownership, invalid-link/coverage rejection, and preservation of the previous output after a failed rebuild. This is a synthetic grid fixture, not a production asset benchmark.

### GPU frontier renderer fixture

The focused Debug renderer integration test reported:

- 100 hierarchy nodes; 58 visited after compaction; 27 visible nodes; 5 depth levels;
- 17 of 296 clusters submitted;
- one GPU count-buffer indirect draw;
- CPU visibility oracle passed, repeated frames and scene rebuild passed;
- 532 unique colors and 576,368 changed pixels in the test's presented-pixel check.

These are fixture diagnostics, not general speedup or production-scale claims.

### Build warnings retained honestly

Builds pass but are not warning-free. Existing warnings include C4996 environment-variable access in `tools/benchmark/bench.cpp` and `apps/engine/main.cpp`, plus D3D9 unused-parameter warnings (C4100) and a Release size conversion warning (C4267). They remain cleanup work.

## 3. Engine and backend implementation

### Engine foundation

- C++23 / CMake project with native Windows build and browser/WASM targets.
- Core scene/mesh validation, camera/math, BSX asset tests, generation-checked RHI/scene handles, transform-only scene refresh, and deferred resource retirement on verified native paths.
- Renderer mesh resources use DeviceLocal buffers on D3D12 and Vulkan; other backends retain HostVisible paths where they do not implement the same residency contract.
- Process diagnostics expose memory and platform counters where available. GPU utilization/VRAM counters are distinct from GPU timestamp duration.

### Backend inventory

| Backend family | Implementation exists | Current scope / caveat |
|---|---|---|
| Direct3D 12 | Yes | Native compute/storage/indirect path; Black-Mesh renderer integration |
| Direct3D 11 | Yes | Reduced/fallback renderer path; selected feature-level tiers |
| Direct3D 9 | Yes | Minimal reduced path with documented index/feature limits |
| Vulkan | Yes | Native Vulkan 1.3 compute/storage/indirect path; Black-Mesh renderer integration |
| OpenGL | Yes | Native WGL/driver-compiled GLSL path |
| WebGL 2 / WebGL 1 | Yes | Browser/WASM paths with reduced features |
| WebGPU | Yes | Browser/WASM first-party C/JS bridge |
| OpenGL ES | **No** | Planned family; implementation and Android/EGL hardware validation remain open |
| Metal | No | Dropped by project directive |

The existence of a backend does not mean every RHI feature is implemented or verified on every version/device. D3D12/Vulkan are the only current implementations of the compute/storage/indirect path. Browser and legacy backends refuse unsupported operations rather than silently emulating them.

## 4. RHI and Frame Graph

### RHI v2.3

D3D12 and Vulkan implement:
- compute pipelines with declared storage-buffer bindings;
- direct dispatch and GPU-generated indirect dispatch;
- explicit whole-buffer state transitions;
- GPU buffer copies and fence-checked readback;
- fixed-count indexed-indirect drawing and GPU count-buffer indexed-indirect drawing;
- fence-aware resource lifetime and native timestamps on the two modern native paths.

The indirect-dispatch contract requires a current, not-yet-consumed compute pipeline, all declared storage bindings, and a valid aligned indirect argument range. Vulkan binds its immutable per-dispatch descriptor snapshot before direct or indirect dispatch; descriptor snapshots are fence-recycled and bounded. D3D12 and Vulkan expose capability checks for count-buffer indirect draws.

Vulkan shader ingestion is intentionally narrower than D3D12: it currently matches registered canonical GLSL source to build-time SPIR-V modules. General arbitrary runtime compute-shader compilation/registration is not implemented. Tests must assert shader and pipeline creation before recording commands, and use a canonical module or deliberately extend the registry.

### Frame Graph v0.3

Frame Graph v0.3 remains a **texture-only** graph compiler/executor. It supports pass dependency inference, stable topological order, read-before-write/cycle validation, abstract texture transitions, lifetimes, alias-slot planning, native offscreen render targets, physical placed texture resources, and fence-aware transient slots.

Compute/storage/indirect dispatch currently lives in the RHI, not in Frame Graph. The graph still does not declare buffer resources or buffer hazards, schedule compute passes, merge render passes, expose generic user pass callbacks, or orchestrate async queues. Do not infer graph support from a low-level RHI feature.

## 5. Black-Mesh: implemented foundations

### Spike A — lossless cluster builder

- Deterministic source/Morton cluster construction.
- Default cluster target 64 triangles, capped at 126 for local 16-bit index representation.
- Cluster-local uint16 indices, conservative bounds, and zero geometric error because the base representation is lossless.
- A deterministic edge-connected cluster builder also exists and is used for recursively merged LOD levels. Base source ingestion remains Morton-based; connected-cluster tail balancing/compactness is not yet robust enough to replace it for arbitrary production meshes.

### Spike B — CPU reference hierarchy

- Deterministic bottom-up tree-shaped hierarchy over immutable Spike-A leaves.
- Exact union AABBs and conservative outward-rounded spheres.
- `geometricError` is the maximum inherited child error; for lossless base leaves this is zero.
- `maxChildSphereReach` is a separate spatial reach measure, not simplification error.
- This is not a shared-child DAG and not the continuous-LOD proxy hierarchy.
- Failed-build publication is transactional. The Release fanout benchmark has 45 measured observations per fanout and reports logical and reserved-memory accounting.

### Formal Spike C — GPU compacted-frontier visibility and indirect submission

D3D12/Vulkan pack the lossless hierarchy breadth-first. The renderer maintains per-depth frontier buffers. Each depth consumes only the compacted visible nodes produced by the previous depth; rejected parents do not enqueue descendants. A GPU compute pass derives indirect dispatch dimensions from the active frontier count. Leaf visibility compacts visible cluster commands and a GPU count buffer drives the final indexed-indirect draw.

Correctness and hardware evidence:
- CPU flat and hierarchy visible sets are compared; GPU readback enforces one-sided no-false-negative behavior (conservative extra visibility is allowed).
- Per-level frontier counts are checked against capacity; visible draw commands are checked for valid/unique cluster references.
- Renderer integration tests cover D3D12 and Vulkan, repeated frames, transform/scene rebuilds, renderer-owned LOD and presented pixels.
- Focused fixture: 58/100 hierarchy nodes visited, 27 visible nodes, 5 levels; 17/296 clusters submitted; one count-buffer indirect draw.
- The RHI tests separately exercise GPU-generated indirect dispatch using a canonical Vulkan-compatible compute module: a first GPU dispatch writes dispatch dimensions, then an indirect dispatch consumes them and readback validates output.

This is a meaningful work-efficiency milestone, but it is not the complete virtual-geometry renderer. The current GPU traversal operates on the lossless cluster hierarchy built for the currently selected mesh; it does not yet traverse the multi-resolution GPU LOD atlas described below.

### CPU continuous and spatial LOD — renderer-owned runtime

Implemented and tested components include:
- deterministic endpoint-collapse QEM simplification over the current position+color mesh representation;
- a separate conservative symmetric mesh-to-mesh Hausdorff upper-bound evaluator;
- parent representation generation and original-triangle ancestry;
- whole-mesh LOD chains and cumulative error accounting;
- connected spatial parent grouping and recursively merged/welded spatial LOD levels;
- source-topology triangle neighbors and cross-level parent/child region links;
- projected-error selection using actual world/view/projection inputs, viewport height, near plane, transform scale bounds, and hysteresis;
- 2:1 neighbor-level balancing and transactional straight/collinear seam stitching;
- per-entity `BlackMeshLodRuntime` ownership in the renderer, with selection updates per frame;
- selected mesh GPU upload only when the selected geometry/frontier changes, avoiding redundant repeated uploads.

The renderer integration tests exercise camera-driven near/far LOD changes and return to the lossless frontier, including D3D12/Vulkan culling/indirect submission and the CPU visibility oracle. The current geometry/attribute model remains position+color. This is a renderer-owned CPU LOD vertical slice, not yet GPU-resident multi-resolution selection.

### Persistent GPU LOD hierarchy / cluster atlas builder

New files in the current uncommitted change:
- `engine/black_mesh_gpu_lod.h/.cpp`
- `tests/black_mesh_gpu_lod_tests.cpp`
- CMake library/test registration.

The builder combines lossless base clusters and simplified parent clusters into one persistent atlas, records hierarchy nodes, roots, finer child links, coarse representation cluster IDs, conservative bounds, and local/cumulative geometric error. Validation checks group and source-triangle coverage, cluster geometry, hierarchy relationships/reachability, bounds, error monotonicity, numeric overflow and allocation failure. Publication is transactional: failed rebuilds preserve previously valid output.

The test fixture produces 9 nodes, 1 root, 16 base clusters, 22 parent clusters, 8 links. **This is a CPU-side atlas construction/validation foundation only.** It is not yet uploaded, made resident, traversed by GPU LOD selection, or consumed by the renderer.

## 6. Measurements — interpretation limits

### GPU hierarchy fanout (RTX 4060 Laptop; Release capture)

| Fanout | D3D12 compute p50 | D3D12 GPU-frame p50 | Vulkan compute p50 | Vulkan GPU-frame p50 |
|---:|---:|---:|---:|---:|
| 2 | 32.768 µs | 76.800 µs | 35.968 µs | 89.664 µs |
| 4 | 20.480 µs | 65.536 µs | 22.880 µs | 76.512 µs |
| 8 | 15.360 µs | 59.392 µs | 18.368 µs | 75.872 µs |
| 16 | 12.288 µs | 57.344 µs | 15.808 µs | 69.888 µs |

These are absolute intervals in the captured workload. Fanout 2→16 reduces measured compute interval by 62.5% on D3D12 and 56.1% on Vulkan, and measured GPU-frame interval by 25.3% and 22.1%. This is a fanout sensitivity result—not a culling speedup. No matched no-culling/direct-draw baseline, production 10M-triangle run, or measured VRAM reduction exists.

The historical fanout workload contains 131,072 triangles / 2,048 clusters, with 240 visible and 1,808 rejected. It is not an engine-scale performance proof. The new 100-node/296-cluster compacted-frontier test is a correctness/work-efficiency fixture, not a paired benchmark.

### Spike B hierarchy benchmark

The Release audit recorded 45 measured observations per fanout. CPU build p50 values were approximately 0.5318 ms (fanout 4), 0.5152 ms (fanout 8), and 0.5207 ms (fanout 16). Logical metadata was 65,616 / 37,536 / 26,304 bytes respectively. No strong CPU optimum emerged; fanout 4 remains the conservative default rather than a proven performance winner.

### Frame Graph paired benchmark

The 20k shared-static paired Release campaign reported CPU p50 around 3% lower in graph mode (within run-to-run noise) while GPU p50 was 7.5% higher on D3D12 and 3.1% higher on Vulkan. The graph used 11,796,480 bytes across three transient slots. No frame-time improvement or VRAM saving is claimed.

Raw captures and their provenance remain in `docs/benchmarks/README.md`.

## 7. Known blockers and non-claims

- No production asset import/clusterization pipeline or .bsx Black-Mesh payload contract.
- The new persistent multi-resolution GPU LOD atlas is not yet uploaded or traversed by the renderer; GPU culling currently traverses a lossless hierarchy for the CPU-selected mesh.
- No robust curved/non-planar/multi-patch LOD transitions.
- No verified preservation of normals, tangents, UVs, material IDs, skinning or deformation through simplification/transition.
- No HZB/occlusion path.
- No visibility-buffer rasterization, deferred material resolve, or general multi-material/multi-mesh submission.
- No virtualized geometry page residency, asynchronous streaming, eviction, or complete VRAM budget policy.
- No measured 10M-triangle Black-Mesh acceptance demo.
- No Nanite parity, Nanite replacement completeness, end-to-end speedup, VRAM saving, or production-readiness claim.
- OpenGL ES remains unimplemented; older backend/version coverage remains uneven.
- Vulkan general shader ingestion beyond canonical build-time SPIR-V modules remains open.
- Compiler warnings listed above remain.

## 8. Working tree and continuation

- Latest committed code at handoff: `cbcf2fb` (`perf(black-mesh): avoid duplicate selected LOD uploads`).
- Earlier relevant commits: `52a4400` GPU frontier dispatch dimensions; `75788b0` GPU hierarchy frontier compaction; `8d3c8c1` count-buffer indexed indirect; `a74c2f9` renderer-owned continuous LOD runtime.
- Uncommitted source: `CMakeLists.txt`, `engine/black_mesh_gpu_lod.cpp`, `engine/black_mesh_gpu_lod.h`, `tests/black_mesh_gpu_lod_tests.cpp`.
- Documentation refresh is part of the handoff change and should be committed with the source/test addition after final diff checks.
- No Git remote is configured in this checkout. Do not claim a push or remote backup.
- `docs/NEXT.md` is the single active continuation checkpoint. Do not use archived handoffs as current instructions.
