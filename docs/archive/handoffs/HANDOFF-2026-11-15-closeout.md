# BLACK ENGINE — HANDOFF 2026-11-15 — CLOSEOUT

> Authoritative closeout for the November 15 Black-Mesh and RHI campaign. This supersedes the earlier Wave 10 RHI handoff wherever its status differs. Black-Mesh remains Black Engine's virtualized-geometry crown subsystem, with Nanite as a historical research reference rather than a demonstrated equivalent; the verified work below is a renderer foundation, not completion of the product vision. See [BLACK_MESH_VISION.md](../../../research/BLACK_MESH_VISION.md) for scope and exit gates.

## Repository and closeout

- Repository: `C:\Users\kiacoder\black-engine`
- Branch at audit: `main`; initial HEAD: `43a8499`.
- No Git remote was configured at audit. A local commit is possible; a GitHub push is not possible until a remote is configured.
- Existing working-tree work was preserved. No reset, clean, stash, or destructive checkout was used.

## Black-Mesh renderer — level-synchronous top-down visibility

The renderer now performs a top-down hierarchy pass on both D3D12 and Vulkan:

1. Build deterministic Spike-A clusters and the Spike-B hierarchy.
2. Validate parent links; reorder nodes root-to-leaf, remap parent indices, and split packed nodes into depth-level buffers.
3. Dispatch the hierarchy visibility kernel once per depth, roots first. Each node consumes its parent's visibility, performs a conservative AABB/frustum test when eligible, and writes its visibility.
4. Dispatch the leaf kernel. Each cluster consumes its parent-node visibility, tests its conservative leaf bounds, and writes one fixed-slot indexed-indirect command.
5. Execute one indexed-indirect draw for the aggregate mesh.

This avoids repeated per-leaf ancestor-chain walks. It is **level-synchronous top-down propagation, not a compacted visible frontier**: every node in each level is dispatched, including nodes whose parent was rejected. GPU visible-ID compaction/count-buffer indirect and branch-frontier scheduling remain open.

Integration tests verify:
- D3D12 and Vulkan native compute/indirect execution.
- Exact GPU command readback against the CPU flat oracle; the CPU hierarchy oracle must also agree.
- A 31-cluster stress fixture with 20 visible and 11 rejected.
- Repeated-frame resource-state reuse.
- Scene-transform rebuild and a second oracle pass.
- Presented pixel content, not merely successful command submission.

## Root-parent sentinel correctness

The hierarchy root uses `UINT32_MAX` / `0xFFFFFFFF` as its no-parent sentinel. The old visibility shaders could expose that sentinel to a speculative/predicated parent-buffer load; D3D12 reproduced device removal in the leaf-culling test.

The fix computes a bounded `safeParent` index before any visibility-buffer lookup in canonical HLSL and GLSL sources, embedded renderer sources, Vulkan canonical source, and Vulkan test shader. The generated SPIR-V arrays for flat, hierarchy, and leaf compute shaders were regenerated and registered. Root sentinels remain semantically visible without becoming out-of-range memory addresses.

## RHI hardening

- D3D12 and Vulkan enforce the same compute binding rule: rebind the compute pipeline before changing storage-buffer bindings after a dispatch.
- Vulkan takes an immutable descriptor-set snapshot for each compute-pipeline bind from a 256-set-per-pipeline/per-frame-slot ring; the frame-slot cursor is recycled only after its fence completes.
- D3D12 `GetCompletedValue()` returns `UINT64_MAX` when the device is removed. The old code could interpret this sentinel as all work completed. `CompletedValue()` now maps device removal to no completed work; `WaitForValue()` detects and reports the device-removed HRESULT, uses bounded polling instead of an infinite wait, and frame/readback waits use the same safe path.
- Vulkan shader ingestion registers exact canonical flat-cull, hierarchy-visibility, and leaf-cull sources, each mapped to its own build-time SPIR-V module. Unknown source/stage pairs are rejected. A general source-hash/build registry remains future work.

## Documentation and research reconciled

- README describes the level-synchronous top-down path and its exact limits.
- CURRENT_STATUS and BACKEND_OPEN_TASKS distinguish implemented/verified top-down propagation from compacted-frontier scheduling and the full virtualized-geometry system.
- Spike D, the RHI compute proposal, research index, MASTER_PLAN, and prior Wave 10 handoff identify the new path and superseded historical statements.
- Older Wave 3–10 handoffs remain historical records; this file is the current closeout summary.

## Verification — Windows / RTX 4060 Laptop GPU

| Configuration | Build | CTest |
|---|---|---|
| Debug | Passed | 28/28 enabled |
| Release | Passed | 28/28 enabled |

29 tests are registered. `rhi_vulkan_igpu` is intentionally disabled because of the documented Intel Vulkan driver crash; it is not counted as a pass.

Focused evidence:
- `renderer_gpu_culling_d3d12`: passed.
- `renderer_gpu_culling_vulkan`: passed.
- `rhi_d3d12`: passed, including multi-pipeline/repeated-UAV readback.
- `rhi_vulkan`: passed, including two dispatches through one pipeline with distinct output-buffer descriptor snapshots.
- Debug and Release full-suite runs each reported 100% of enabled tests passed.

## Performance and remaining scope

No GPU frame-time speedup or VRAM-saving claim is made for the top-down path. The final Release 20k direct-vs-Frame-Graph paired campaign remains mixed: graph GPU p50 is +7.5% on D3D12 and +3.1% on Vulkan; CPU differences are near run-to-run noise. The top-down culling path still needs dedicated GPU compute timing, node-visit/work counters, larger-scale geometry tests, and VRAM measurement.

Still open for the full Black-Mesh crown system:
- Compacted visible-node/cluster frontier and GPU visible-ID compaction/count-buffer indirect.
- Visibility-buffer rasterization and deferred material resolve.
- HZB/depth-pyramid occlusion and temporal stability.
- Simplification, continuous LOD/error selection, shared-child DAG deduplication.
- Multi-material/multi-mesh metadata and production asset integration/tooling.
- FrameGraph buffer resources, residency/streaming, and asynchronous page/cluster loading.
- End-to-end large-scene performance and VRAM proof, including the ≥10M-triangle no-manual-LOD Phase 1 gate.

## Git closeout

This closeout handoff is included in the final repository commit. The commit identifier is available from `git log -1`; the working tree was verified clean immediately after the commit. No push is claimed because no Git remote was configured at the initial audit.
