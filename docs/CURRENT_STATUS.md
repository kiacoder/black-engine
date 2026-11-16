# Black Engine — current implementation status

**Snapshot:** 2026-11-16 (Windows / NVIDIA GeForce RTX 4060 Laptop GPU)
**Repository:** C:\Users\kiacoder\black-engine
**Baseline commit before this reconciliation:** 157c6af — Build Black-Mesh recursive LOD and GPU culling foundation.
**Current worktree:** contains the follow-on RHI indirect-dispatch validation/test correction and this documentation reconciliation. It is not yet committed.

> This file is the only current implementation snapshot. Historical handoffs are in archive/handoffs/; they are not competing sources of current status. Product intent and acceptance criteria live in MASTER_PLAN.md and research/BLACK_MESH_VISION.md.

## 1. Executive state

Black Engine is an open-source C++23 multi-backend engine foundation. Its strategic crown systems are Black-Mesh (virtualized geometry / Nanite-equivalent ambition) and Black-Horizon (dynamic global illumination). These are active development goals, not completed production systems.

The current Black-Mesh implementation has three substantive foundations:

1. **Lossless cluster and hierarchy data:** deterministic Spike-A clusters and a conservative Spike-B tree-shaped hierarchy.
2. **GPU hierarchy visibility and indexed-indirect rendering:** formal Spike C, implemented on D3D12 and Vulkan using level-synchronous node traversal, leaf culling, and fixed-count indirect commands.
3. **CPU continuous/spatial LOD research foundation:** QEM simplification, conservative geometric-error estimation, parent representations, spatial groups, ancestry links, view-dependent frontier selection, 2:1 balancing, and a straight-boundary seam stitcher. A selected CPU frontier can be converted to renderer-ingestible mesh data; a D3D12 vertical slice has been exercised.

This is meaningful engine technology, but **Black-Mesh is not complete**. The renderer does not own continuous-LOD selection, GPU visible-frontier compaction is absent, and streaming/residency, visibility-buffer rasterization/material resolve, general production attributes/materials, and the 10-million-triangle acceptance scene remain unfinished.

## 2. Fresh verification snapshot

**Reference machine:** Windows, NVIDIA GeForce RTX 4060 Laptop GPU. Native integration tests also enumerate Intel integrated graphics for selected APIs.

| Check | Debug | Release |
|---|---:|---:|
| Build | Passed | Passed |
| CTest registered | 37 | 37 |
| Enabled tests | 36 | 36 |
| Passed | **36** | **36** |
| Failed | 0 | 0 |
| Disabled | 1 | 1 |
| Total test run | 10.68 s | 6.65 s |

The disabled test is rhi_vulkan_igpu. Its disabled state is deliberate and must not be reported as a pass. The RTX 4060 Vulkan and D3D12 RHI tests pass, as do the D3D12/Vulkan renderer GPU-culling integration tests.

The suite covers geometry validation, math/camera, mesh/scene ownership, BSX assets, Black-Mesh cluster building, simplification, geometric error, parent representations, whole-mesh LOD, transitions, recursive spatial LOD, spatial LOD, LOD selection, hierarchy and CPU culling, Frame Graph, frame arena, renderer scenes, D3D11/Vulkan/OpenGL scene paths, D3D12/Vulkan GPU culling, retirement, diagnostics, RHI capabilities, native RHI tests, and selected integrated-GPU tests.

### Build warnings retained honestly

Both configurations complete successfully, but this is not a warning-free build. Observed warnings include:
- C4996: getenv in tools/benchmark/bench.cpp and _wgetenv in apps/engine/main.cpp.
- D3D9 warnings: unused stageTarget and depth parameters (C4100), plus size_t to uint32_t conversion (C4267) in the Release build.

These warnings did not fail the builds. They remain cleanup work and are not silently described as fixed.

## 3. Engine and backend implementation

### Engine foundation

- C++23 / CMake project with native Windows build and browser/WASM targets.
- Core scene/mesh validation, camera/math, BSX asset tests, generation-checked RHI/scene handles, transform-only scene refresh, and deferred resource retirement on verified native paths.
- Renderer mesh resources use DeviceLocal buffers on D3D12 and Vulkan; other backends retain HostVisible paths where they do not implement the same residency contract.
- Process diagnostics expose memory and platform counters where available. GPU utilization/VRAM counters are distinct from GPU timestamp duration.

### Backend inventory

| Backend family | Implementation exists | Current scope / caveat |
|---|---|---|
| Direct3D 12 | Yes | Founding native renderer; complete current compute/storage/indirect path |
| Direct3D 11 | Yes | Reduced/fallback renderer path; selected feature-level tiers |
| Direct3D 9 | Yes | Minimal reduced path with documented index/feature limits |
| Vulkan | Yes | Native Vulkan 1.3 path; complete current compute/storage/indirect path |
| OpenGL | Yes | Native WGL/driver-compiled GLSL path |
| WebGL 2 / WebGL 1 | Yes | Browser/WASM paths with reduced features |
| WebGPU | Yes | Browser/WASM first-party C/JS bridge |
| OpenGL ES | **No** | Planned family; implementation and Android/EGL hardware validation remain open |
| Metal | No | Dropped by project directive |

The existence of a backend does not mean it implements every RHI feature or has been verified on every version/device. D3D12/Vulkan are the only current implementations of the compute/storage/indirect path. The browser and legacy backends honestly refuse unsupported operations rather than silently emulating them.

## 4. RHI and Frame Graph

### RHI v2.2

The RHI contract is v2.2, dated 2026-11-16. D3D12 and Vulkan implement:
- compute pipelines with declared storage-buffer bindings;
- direct dispatch and GPU-generated indirect dispatch;
- explicit whole-buffer state transitions;
- GPU buffer copies and fence-checked readback;
- fixed-count indexed-indirect drawing;
- fence-aware resource lifetime, and native timestamps on the two modern native paths.

The indirect-dispatch follow-up hardened both backends to reject missing/consumed compute-pipeline binding snapshots. Vulkan binds its per-dispatch descriptor-set snapshot immediately before direct or indirect dispatch. Its descriptor ring is fence-recycled and bounded; exhaustion fails with a diagnostic.

Vulkan shader ingestion is intentionally narrower than D3D12: it currently matches registered canonical GLSL source to build-time SPIR-V modules. General arbitrary runtime compute-shader compilation/registration is not yet implemented. Tests must assert shader and pipeline creation before recording commands, and must use a canonical module or extend the build-time module registry.

### Frame Graph v0.3

Frame Graph v0.3 is a **texture-only** graph compiler/executor. It supports pass dependency inference, stable topological order, read-before-write/cycle validation, abstract texture transitions, lifetimes, alias-slot planning, native offscreen render targets, physical placed texture resources, and fence-aware transient slots. The current D3D12/Vulkan renderer path is a scene pass followed by an offscreen copy-composite pass.

Compute/storage/indirect dispatch currently lives in the RHI, not in Frame Graph. The graph still does not declare buffer resources or buffer hazards, schedule compute passes, merge render passes, expose generic user pass callbacks, or orchestrate async queues. The current renderer graph has one transient color target; its three-slot pool totals 11,796,480 bytes at 1280×720 RGBA8. Physical aliasing is proven by separate two-image tests, but no production-renderer VRAM reduction is claimed.

## 5. Black-Mesh: implemented foundations

### Spike A — lossless cluster builder

- Deterministic source/Morton cluster construction.
- Default cluster target 64 triangles, capped at 126 for local 16-bit index representation.
- Cluster-local uint16 indices, conservative bounds, and zero geometric error because the base representation is lossless.
- A deterministic edge-connected cluster builder also exists and is used for recursively merged LOD levels. Base source ingestion remains Morton-based; connected-cluster tail balancing/compactness is not yet robust enough to replace it for arbitrary production meshes.

### Spike B — CPU hierarchy

- A deterministic bottom-up tree-shaped hierarchy over immutable Spike-A leaves.
- Exact union AABBs and conservative outward-rounded spheres.
- geometricError is the maximum inherited child error; for lossless base leaves this is zero.
- maxChildSphereReach is a separate spatial reach measure, not a simplification error.
- This is not a shared-child DAG, not a proxy-geometry hierarchy, and not an LOD hierarchy.
- The 2026-11-16 audit made failed-build publication transactional and recorded a Release fanout benchmark with 45 measured observations per fanout and logical/reserved-memory accounting.

### Formal Spike C — GPU hierarchy culling and fixed-count indirect draw

The implementation packs hierarchy nodes root-to-leaf. D3D12/Vulkan execute one visibility dispatch per hierarchy depth, followed by leaf culling. The leaf stage writes one fixed indirect command slot per cluster; rejected clusters receive zero index/instance counts; the renderer issues one indexed-indirect draw.

Correctness evidence:
- CPU flat and hierarchy visible sets agree exactly.
- GPU readback enforces one-sided no-false-negative behavior; conservative extra visibility is allowed.
- Tests cover repeat frames, transform rebuilds, stress fixtures and presented pixels.
- Debug/Release GPU integration tests pass on D3D12 and Vulkan on the RTX 4060.
- GPU-generated indirect-dispatch dimensions are exercised in the RHI test using a canonical Black-Mesh compute shader and a two-pass GPU write → indirect consume path.

The implementation is **level-synchronous**, not a compacted visible frontier: it still dispatches every node in each depth, including descendants whose parent was rejected. It has no visible-ID compaction/count buffer, no indirect count-buffer submission, and no HZB occlusion. The formal name is Spike C. The detailed GPU report keeps its historical filename black-mesh-spike-d-gpu-driven-culling.md; “Spike D” in that filename means the earlier working label, not a separate current milestone.

### CPU continuous and spatial LOD foundation

Implemented and tested components include:
- deterministic endpoint-collapse QEM simplification over the current position+color mesh representation;
- conservative symmetric mesh-to-mesh Hausdorff upper-bound estimation with bounded work;
- parent representation generation and original-triangle ancestry;
- whole-mesh LOD-chain construction and cumulative error accounting;
- connected spatial parent grouping and recursively merged/welded spatial LOD levels;
- source-topology triangle neighbors and cross-level parent/child region links;
- projected-error selection with hysteresis and 2:1 neighbor-level balancing;
- T-junction detection and symmetric splitting of straight/collinear seams, with transactional stitching/merge.

Two useful synthetic fixtures:
- Whole-mesh chain: 128 → 64 → 32 triangles; cumulative conservative error 1.00018 mesh units.
- Recursive spatial fixture: 256 → 144 → 86 triangles; 8 LOD-1 groups → 1 root group; cumulative conservative error 2.90139 source-mesh units; original source-triangle ancestry is retained.

These are bounded synthetic CPU fixtures, not production asset results. QEM cost is not a geometric-error bound. The separate conservative error evaluator supplies the bound. The seam stitcher currently handles straight/collinear edge cases; curved/non-coplanar boundaries, multi-patch corners, and general attribute/material seams remain open.

The selected CPU frontier can be merged into renderer-ingestible MeshData and has been exercised through the D3D12 GPU culling/indirect path. Renderer-owned runtime LOD selection is not implemented, and the CPU frontier path has not been verified through Vulkan rendering.

## 6. Measurements — interpretation limits

### GPU hierarchy fanout (RTX 4060 Laptop; Release capture)

| Fanout | D3D12 compute p50 | D3D12 GPU-frame p50 | Vulkan compute p50 | Vulkan GPU-frame p50 |
|---:|---:|---:|---:|---:|
| 2 | 32.768 µs | 76.800 µs | 35.968 µs | 89.664 µs |
| 4 | 20.480 µs | 65.536 µs | 22.880 µs | 76.512 µs |
| 8 | 15.360 µs | 59.392 µs | 18.368 µs | 75.872 µs |
| 16 | 12.288 µs | 57.344 µs | 15.808 µs | 69.888 µs |

These figures measure absolute intervals in the captured workload. Fanout 2→16 reduces measured compute interval by 62.5% on D3D12 and 56.1% on Vulkan, and reduces the measured GPU frame interval by 25.3% and 22.1%, respectively. This is a fanout sensitivity result—not a culling speedup. There is no comparable no-culling/direct-draw baseline, no production 10M-triangle run, and no measured VRAM reduction.

The GPU fixture contains 131,072 triangles / 2,048 clusters, with 240 visible and 1,808 rejected. It is a workload/correctness fixture, not an engine-scale performance proof.

### Spike B hierarchy benchmark

The Release audit recorded 45 measured observations per fanout. CPU build p50 values were approximately 0.5318 ms (fanout 4), 0.5152 ms (fanout 8), and 0.5207 ms (fanout 16). Logical metadata was 65,616 / 37,536 / 26,304 bytes respectively. No strong CPU optimum emerged; fanout 4 remains the conservative default rather than a proven performance winner.

### Frame Graph paired benchmark

The 20k shared-static paired Release campaign reported CPU p50 around 3% lower in graph mode (within run-to-run noise) while GPU p50 was 7.5% higher on D3D12 and 3.1% higher on Vulkan. The graph used 11,796,480 bytes across the three transient slots. No frame-time improvement or VRAM saving is claimed.

Raw captures and their provenance remain in benchmarks/README.md. The archived monolithic backend ledger is retained under archive/ledgers/.

## 7. Known blockers and non-claims

- No production asset import/clusterization pipeline or .bsx Black-Mesh payload contract.
- No renderer-owned camera/view-dependent LOD/frontier selector or production scene integration.
- No robust curved/non-planar/multi-patch LOD transitions.
- No verified preservation of normals, tangents, UVs, materials, skinning, or deformation through the simplification/transition pipeline.
- No GPU visible-frontier compaction, count-buffer indirect, HZB/occlusion path, or general compute graph.
- No visibility-buffer rasterization, deferred material resolve, or general multi-material/multi-mesh submission.
- No virtualized geometry page residency, streaming, or complete VRAM budget policy.
- No measured 10M-triangle Black-Mesh acceptance demo.
- No Nanite parity, Nanite replacement completeness, speedup, VRAM saving, or production-readiness claim.
- OpenGL ES remains unimplemented; older backend/version coverage remains uneven.
- Vulkan general shader ingestion beyond canonical build-time SPIR-V modules remains open.

## 8. Working tree and continuation

- Baseline commit: 157c6af.
- The present reconciliation includes source/test changes for indirect-dispatch state validation and the GPU-generated-dispatch regression test, plus documentation restructuring.
- No Git remote is configured on this checkout, so no push can be performed from this repository.
- The single continuation checkpoint is NEXT.md; do not use archived handoffs as active instructions.
