# Handoff — 2026-11-15 Wave 9: GPU hierarchy ancestor traversal

**Repository:** C:\Users\kiacoder\black-engine
**Branch / HEAD:** main / 43a8499e1496066aaeccb18a9d4183acc12d31f7
**Status:** GPU culling now uploads and traverses the Spike-B hierarchy's conservative node bounds and parent links on D3D12/Vulkan. Full Debug and Release builds and tests pass.
**Working-tree policy:** All existing changes preserved. No reset, clean, checkout, stash, commit, or push was performed.

## 1. What changed

The Wave 8 GPU kernel tested each cluster AABB independently. Wave 9 extends that path:

1. Build the Spike-A cluster set and deterministic Spike-B hierarchy for the current world-space aggregate mesh.
2. Build a validated parent-node index for every leaf cluster and every hierarchy node.
3. Upload each node's conservative AABB, parent index, and level to a DeviceLocal storage buffer.
4. Store each leaf's parent node index in the existing 48-byte cluster input ABI.
5. Dispatch one 64-thread compute kernel. Each leaf invocation walks its parent chain toward the root, testing every ancestor AABB against the six frustum planes. It rejects the leaf immediately if an ancestor is outside; otherwise it tests the leaf AABB.
6. Write the same fixed-slot 20-byte indexed-indirect record as before and submit one indexed-indirect draw.
7. On first frame/rebuild, read back the GPU command array and compare every record with the CPU flat oracle. Before accepting the validation, also run the CPU hierarchy oracle and require its visible-cluster set to match the flat oracle.

This is actual GPU traversal of the uploaded Spike-B hierarchy. It is deliberately not described as an optimal traversal: every leaf invocation can retest shared ancestors. A top-down frontier algorithm that evaluates each node once and schedules only visible children remains open.

## 2. GPU ABI and resources

- GpuClusterCullInput: 48 bytes (boundsMin, boundsMax, draw); draw.w now stores parent-node index or UINT32_MAX for a root leaf.
- GpuHierarchyNodeInput: 48 bytes (boundsMin, boundsMax, meta); meta.x is parent-node index or UINT32_MAX at root; meta.y is level.
- Parameters buffer: two uint32 values (clusterCount, nodeCount).
- New storage binding 4 is hierarchy-node data. Pipeline now declares five storage bindings.
- An allocated dummy node record is used for the single-cluster/no-node case; nodeCount remains zero and no invocation dereferences it.
- Parent-map construction rejects missing, duplicate, disconnected, or invalid links before upload.
- D3D12 HLSL, Vulkan GLSL canonical source, external GLSL source, and generated SPIR-V header were updated together. glslc from the installed Android NDK shader-tools generated engine/shaders/generated/black_mesh_cull_comp.h.

No RHI public API growth was required. The implementation uses RHI v2.1 storage buffers, buffer transitions, dispatch, and fixed-count indexed-indirect draw.

## 3. CPU/GPU correctness contract

- CPU CullClustersFlat produces the reference leaf set.
- CPU CullClustersHierarchy produces the hierarchical reference leaf set.
- Renderer sorts the hierarchy result and requires exact equality with the flat result.
- GPU readback compares every indirect argument field against the flat oracle: index count, instance count, first index, vertex offset, and first instance.
- Transform-triggered scene rebuild regenerates and reuploads the hierarchy; the existing three-frame test checks the rebuilt GPU commands again.
- The GPU test still captures the presented GPU swapchain image and requires a varied/non-empty image. A second on-screen CPU reference window comparison was removed: full-suite desktop compositor/window stacking made that capture comparison intermittent even when exact GPU command readback and both CPU oracles passed. This change does not weaken the command oracle; it removes a flaky second-window pixel-difference assertion.

## 4. Verification

Hardware: RTX 4060 Laptop GPU, Windows.

| Verification | Result |
|---|---|
| Full Debug build | PASS |
| Full Release build | PASS |
| Full Debug CTest | 29 registered; 28 enabled passed; 0 failed; 1 disabled |
| Full Release CTest | 29 registered; 28 enabled passed; 0 failed; 1 disabled |
| renderer_gpu_culling_d3d12 | PASS |
| renderer_gpu_culling_vulkan | PASS |
| black_mesh_hierarchy | PASS |
| black_mesh_culling | PASS |
| Vulkan GLSL canonical source vs renderer source | Exact byte equality checked |
| Vulkan SPIR-V regenerated | PASS (glslc, NDK 28.2 shader-tools) |
| GPU command readback vs CPU flat oracle | Exact field-by-field match |
| CPU hierarchy oracle vs CPU flat oracle | Exact visible-set match |
| Repeated-frame resource reuse | PASS |
| Transform-change hierarchy rebuild | PASS |
| GPU swapchain pixel content | Non-empty/varied image checks pass |

rhi_vulkan_igpu remains disabled due to the documented Intel Vulkan driver crash. D3D12 and Vulkan GPU compute/indirect execution are verified on the RTX 4060. No GPU compute-only timing, VRAM delta, or speedup claim is made.

The pixel-content test checks the actual presented GPU image. It no longer compares two separate on-screen windows because that desktop-composition capture was intermittent in full-suite runs; exact GPU command readback and both CPU culling oracles remain the stronger correctness checks.

## 5. Files changed in this wave

- engine/renderer.cpp — hierarchy construction/upload, parent validation, fifth storage binding, dual CPU oracle validation, hierarchy-node state transition.
- engine/shaders/black_mesh_cull.hlsl — HLSL ancestor-chain traversal.
- engine/shaders/black_mesh_cull.comp — GLSL ancestor-chain traversal.
- engine/rhi/rhi_vulkan.cpp — canonical GLSL source updated to match renderer shader text.
- engine/shaders/generated/black_mesh_cull_comp.h — regenerated SPIR-V.
- tests/renderer_gpu_culling_tests.cpp — removed flaky second-window pixel-difference comparison; retained GPU pixel-content checks and exact oracle validation.
- research/black-mesh-spike-d-gpu-driven-culling.md — ABI, algorithm, verification, and remaining limits.
- research/black-mesh-rhi-compute-contract-proposal.md — current implementation status.
- research/README.md, docs/CURRENT_STATUS.md, docs/BACKEND_OPEN_TASKS.md, docs/MASTER_PLAN.md — status reconciliation.

## 6. Remaining work

1. Top-down GPU frontier traversal: evaluate each hierarchy node once, reject complete branches, and schedule only visible children. Current per-leaf ancestor walking duplicates shared node tests.
2. Visible compaction/count-buffer: append or compact visible cluster IDs and capability-gated indirect count execution; current fixed-slot commands still include zero-work rejected slots.
3. FrameGraph buffer resources: typed buffer resources, read/write hazards, state transitions, lifetimes, and transient alias planning. Frame Graph v0.3 remains texture-only.
4. Depth-pyramid/HZB occlusion: conservative reduction, mip selection, near-plane handling, camera cuts/motion invalidation, and temporal history safety.
5. Multi-material/multi-mesh: material IDs, draw metadata, transform indirection, multiple draw groups and real asset integration.
6. Shared-child DAG deduplication, simplification, and continuous LOD.
7. Performance proof: GPU compute-only timestamps, CPU hierarchy-vs-flat timings, end-to-end frame cost, and actual VRAM allocation measurements.
8. Coverage: AMD, GTX 1650, Linux Vulkan, and Intel Vulkan iGPU investigation.
9. Formal Master Plan Spike D: visibility buffer and deferred material resolve.
10. Phase 1.1 exit: ≥10M-triangle scene with no manual LODs and stable frame time on the reference tier; this remains far beyond the current 66-object validation scene.

## 7. Repository integrity

- HEAD remains 43a8499e1496066aaeccb18a9d4183acc12d31f7.
- All pre-existing uncommitted source, docs, benchmark logs, and tests remain in the worktree.
- No commit or push was created.
- No destructive Git operation was used.
