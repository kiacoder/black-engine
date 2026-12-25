# Black Engine — Gemini Handoff (2026-11-16)

## Mission and working rules

Continue the existing Black Engine repository at `C:\Users\kiacoder\black-engine` on the already-authorized Windows development machine. The main objective is Black-Mesh: Black Engine's virtualized geometry system, with Nanite as a research reference, not a demonstrated equivalent. Do not restart, replace, or simplify the existing implementation. First inspect the live worktree and this handoff.

Owner's engineering rule: do not leave stranded partial capabilities. Complete each subsystem end-to-end to a defensible quality bar before moving on. Be autonomous but not careless: preserve existing user changes, inspect before editing, use serialized builds (`/m:1`) to protect the laptop, capture logs, test Debug and Release, verify actual GPU behavior, update docs/research, and never claim unmeasured speedups. Avoid long simultaneous GPU stress workloads. At the end, stop only processes you started and verify no such processes remain. Do not publish or push without explicit instruction. Meaningful commits are expected when a coherent milestone is fully verified; inspect repository visibility and secrets before any remote publication.

## Repository state at handoff

- Branch: `main`.
- The worktree contains a large, intentional, uncommitted Black-Mesh campaign: modified renderer/RHI/shaders/tests/docs/research plus new CPU LOD, spatial LOD, simplification, hierarchy, transition, benchmark, and shader tooling files. This is not disposable build output. Preserve it.
- A full Debug CTest run was executed during the handoff session: **36/36 enabled tests passed, 0 failed**; 37 registered, with `rhi_vulkan_igpu` disabled. Raw log: `build\black-mesh-resume-debug-ctest.log`.
- Formal Spike C handoff records full Debug and Release builds and CTest passing 36/36 enabled tests for both configurations (37 registered; Intel Vulkan-iGPU disabled). CPU-frontier handoff records full Debug/Release builds passing after its changes, but explicitly says the full CTest suite had not yet been rerun after that final wave. Re-run Release CTest before relying on it.
- No source-code changes were made during the final handoff session. The latest action was a successful full Debug CTest run and repository/documentation inspection.
- No active terminal sessions remained when checked.

## Implemented and verified foundation

### Spike A/B/C GPU path
- Lossless cluster construction and conservative cluster hierarchy.
- D3D12 and Vulkan actual GPU compute hierarchy culling, per-depth visibility propagation, leaf culling, 20-byte indexed-indirect command generation, explicit RHI buffer transitions, native indirect execution and readback.
- CPU flat and CPU hierarchy visibility oracles agree exactly; GPU readback enforces no false negatives while allowing conservative false positives.
- Repeated-frame reuse, transform rebuild, frustum-edge/near-plane cases, and non-empty presented pixels tested.
- Full Debug/Release builds and prior formal Spike C tests pass. This is real native GPU execution, not CPU emulation.
- Not yet a compacted visible frontier: all hierarchy nodes at each depth are dispatched, and fixed-slot indirect commands are emitted per cluster.
- No direct/no-culling baseline, HZB, visibility buffer, production multi-material batching, VRAM delta, or large-asset performance claim.

### CPU spatial LOD / mixed-LOD path
- Connected bounded clusters are used for merged recursive levels; base/source ingestion still uses Morton clustering.
- Recursive spatial LOD fixture: 256 → 144 → 86 triangles; eight LOD1 groups map to one LOD2 root; cumulative conservative error bound 2.90139 mesh units.
- Original-source triangle ancestry and source-edge adjacency; explicit nested child-to-parent group links.
- View-dependent CPU frontier selection with projected geometric error and hysteresis.
- 2:1 neighbor-level balancing, mixed-level seam identification, transactional boundary stitching, and merge to renderer-ingestible indexed MeshData.
- The stitched CPU-selected frontier is submitted through Scene and the existing D3D12 GPU cluster-culling/indirect-draw path; CPU oracle checks pass in Debug and Release.
- Synthetic three-level mixed-LOD test reduces T-junction count from 1 to 0.
- CPU selector still scans source-triangle coverage/adjacency. This is a correctness/reference path, not scalable per-frame GPU traversal.
- Seam support is limited to straight/collinear shared boundaries and current position/color vertex attributes. Curved/non-coplanar seams, normals/tangents/UVs/materials, skinning, deformation, and GPU-safe morphing remain open.
- Connected base clustering is not yet ready to replace Morton ingestion: tiny/skinny tail clusters can be difficult for the current boundary-preserving QEM reducer.

## Exact next actions — do not skip gates

1. **Establish current truth.** Run `git status --short --branch`, inspect the latest handoffs and `docs/CURRENT_STATUS.md`, `docs/BACKEND_OPEN_TASKS.md`, `research/20-black-mesh-continuous-lod.md`, `research/BLACK_MESH_VISION.md`, and the formal Spike C handoff. Inspect diffs before edits.
2. **Finish verification first.** Re-run Release full build and Release CTest serialized (`/m:1`, one test process at a time); retain Debug CTest log. Run `git diff --check`. The documented Intel Vulkan-iGPU test is disabled and must remain explicitly disclosed.
3. **Resolve base connected-cluster ingestion.** Improve tail-cluster rebalancing/compactness and parent-group construction. Prove deterministic complete source coverage, edge connectivity, bounded cluster sizes, no non-manifold output, robust failure behavior, and useful simplification on skinny/disconnected/non-planar adversarial meshes. Do not switch base ingestion from Morton until the full asset/test corpus proves it.
4. **Build a real mixed-LOD asset test harness.** Add non-planar and curved-boundary fixtures, multi-patch transitions, reversed edge orientation, holes/boundaries, incompatible attributes/material seams, and camera motion that repeatedly refines/coarsens. Current straight-edge synthetic test is insufficient.
5. **Bring CPU frontier into the renderer contract.** Define immutable per-frame LOD selection inputs/outputs, ownership, lifetime, visibility, and failure/overflow semantics. Avoid coupling the renderer to test-only CPU structures. Provide a working D3D12 and Vulkan vertical slice that submits the same selected frontier and validates exact CPU oracle coverage. No silent fallback that drops geometry.
6. **GPU-resident hierarchy traversal and compacted visible frontier.** Replace level-wide dispatch of all nodes with a measured strategy (level-synchronous compaction, wavefront/queue, or hybrid). Add bounded visible-ID/count buffers, capacity/overflow detection and conservative fallback. Preserve exact CPU-oracle/no-false-negative checks. Implement D3D12 and Vulkan; measure node tests, cluster tests, dispatch count, compaction cost, GPU p50/p95, CPU recording, memory, and overflow.
7. **FrameGraph/RHI buffer resources.** Extend the graph with typed buffer resources, read/write/indirect/transfer access, explicit hazards/barriers, lifetimes, fence-safe reuse and diagnostics. The current graph is texture-only; do not pretend the existing direct RHI transitions are graph-managed.
8. **HZB/occlusion.** Current renderer is forward-Z (near=0, far=1, clear=1, LESS); HZB must use maximum-depth reduction and conservative nearest-depth tests. Compute RHI currently lacks sampled-texture bindings; add the required contract before HZB. Test camera cuts, disocclusion, near-plane crossing and no false-negative visibility.
9. **Visibility buffer + material resolve.** Define stable cluster/triangle ID ABI, raster path, depth behavior and resolve; compare exact pixels and bandwidth/resolve costs against the existing path.
10. **Streaming and scale.** Define page residency budgets, prioritization, in-flight limits, cancellation and memory-pressure recovery. Build a reproducible non-planar real-asset benchmark and reach the vision's ≥10M-triangle no-manual-LOD demo gate. Measure actual VRAM/allocation and end-to-end performance; no claim from synthetic grid fixtures.
11. **Polish, audit, commit.** Finish diagnostics/tools, failure paths, documentation and competitor research. Update `CURRENT_STATUS.md`, `BACKEND_OPEN_TASKS.md`, master plan, research index, and a new handoff. Run all Debug/Release builds/tests, diff check, inspect git diff and secrets, then make one or more meaningful local commits. Do not push unless asked.

## Current technical limitations / honesty rules

- Black-Mesh is **not yet Nanite-equivalent**. It has a genuine D3D12/Vulkan GPU hierarchy-culling + indirect-draw vertical slice and a CPU mixed-LOD reference pipeline, but not an integrated GPU-resident virtualized geometry renderer.
- No production asset / ≥10M triangle / streaming / VRAM / no-manual-LOD acceptance claim.
- GPU benchmark numbers in `docs/HANDOFF-2026-11-16-black-mesh-spike-c.md` are absolute timings and fanout sensitivity only, not speedups; no direct/no-culling baseline exists.
- FrameGraph v0.3 is texture-only.
- HZB is design-only; compute sampled-texture binding is missing.
- Multi-material/multi-mesh submission, visibility-buffer rasterization, page residency/streaming, temporal occlusion, and production vertex attributes remain incomplete.
- Keep Intel Vulkan-iGPU test disabled unless the driver issue is specifically resolved and retested.

## Useful files

- `docs/HANDOFF-2026-11-16-black-mesh-cpu-frontier.md`
- `docs/HANDOFF-2026-11-16-black-mesh-spike-c.md`
- `docs/HANDOFF-2026-11-16-black-mesh-connected-clusters.md`
- `docs/HANDOFF-2026-11-16-black-mesh-recursive-group-links.md`
- `docs/HANDOFF-2026-11-16-black-mesh-spatial-lod-neighbors.md`
- `docs/CURRENT_STATUS.md`
- `docs/BACKEND_OPEN_TASKS.md`
- `docs/MASTER_PLAN.md`
- `research/BLACK_MESH_VISION.md`
- `research/20-black-mesh-continuous-lod.md`
- `research/black-mesh-spike-c-culling.md`
- `research/black-mesh-spike-d-gpu-driven-culling.md`
- `research/black-mesh-spike-b-cluster-hierarchy.md`
- `docs/benchmarks/2026-11-16-black-mesh-spike-c-gpu-d3d12.txt`
- `docs/benchmarks/2026-11-16-black-mesh-spike-c-gpu-vulkan.txt`

## First instruction for Gemini

Resume in the existing worktree. First report the exact branch, dirty-file count, current full test status and active sessions. Then finish Release verification and reconcile documentation. After that, continue the next engineering gate; do not just write a plan and stop. Preserve every existing modification. Report honest percent progress and update this handoff at each coherent milestone.
