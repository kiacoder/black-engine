# Black Engine handoff — 2026-11-16 (formal Spike C: GPU cluster culling + indirect draw)

## Scope and verdict

Continued the formal Black-Mesh Phase 1.1 Spike C campaign in the existing Windows repository. The selected vertical slice is the existing level-synchronous top-down GPU hierarchy visibility path followed by fixed-count indexed-indirect cluster drawing. The CPU flat culler is the visibility oracle; the CPU hierarchy traversal is an independent hierarchy oracle. The CPU flat and hierarchy visible sets must match exactly. GPU readback is checked one-sided: no CPU-visible cluster may be rejected, while conservative GPU false positives are allowed because the float32 kernel uses a wider boundary margin.

**Implemented and hardware-verified:** D3D12 and Vulkan compute dispatch, per-depth node visibility propagation, leaf visibility, GPU-written 20-byte indexed-indirect commands, native indirect execution, explicit buffer-state barriers, and readback comparison against the CPU oracle. This is actual GPU execution, not CPU emulation.

**Not implemented:** compacted visible-frontier scheduling, visible-ID/count-buffer indirect, HZB/depth-pyramid occlusion, sampled-texture compute bindings, FrameGraph buffer resources, async compute, multi-material/multi-mesh submission, or a direct/no-culling performance baseline.

## Hardware and backend selection

- Machine: Lenovo 21N5; Intel Core i9-14900HX; 32 GiB RAM.
- GPU: NVIDIA GeForce RTX 4060 Laptop GPU, 8,188 MiB reported by `nvidia-smi`; NVIDIA driver 596.49.
- D3D12: selected through the benchmark's explicit `SetGpuHint("nvidia")` path.
- Vulkan: Vulkan 1.4 runtime; the same explicit NVIDIA hint selects the discrete NVIDIA vendor path. The actual RTX 4060 is present in `vulkaninfo --summary`.
- Intel RaptorLake-S UHD is present. The Intel Vulkan-iGPU CTest remains disabled because of its previously documented driver crash; no Vulkan-iGPU result is claimed.

## Representation, RHI, and synchronization

- Spike-A lossless clusters remain the leaves; Spike-B supplies conservative hierarchy AABBs.
- The renderer packs hierarchy nodes root-to-leaf, remaps parent indices, and stores nodes by depth. One compute dispatch runs per depth. Every node in every depth is dispatched; a rejected parent gates its descendants' AABB tests but does not compact them out of the dispatch.
- The leaf kernel consumes parent visibility, conservatively tests leaf bounds, and writes one 20-byte indexed-indirect command per cluster. Rejected commands have zero index and instance counts. The renderer issues one fixed-count `DrawIndexedIndirect` call.
- D3D12/Vulkan RHI v2.1 exposes compute pipelines, storage-buffer bindings, dispatch, whole-buffer transitions, copies/readback, and fixed-count indexed-indirect execution. Storage-write/read/indirect/copy dependencies are explicit RHI transitions on the graphics queue. The RHI contract requires a fresh pipeline binding before changing storage bindings after a dispatch; Vulkan uses fence-recycled descriptor snapshots.
- Frame Graph v0.3 is texture-only. It cannot own the hierarchy/visibility/argument buffers or derive their hazards. The verified renderer therefore uses the existing RHI buffer contract directly; it does not duplicate or pretend to extend the graph.
- Renderer integration checks every CPU-visible cluster against GPU command readback and fails on a GPU false negative or malformed command. It permits extra GPU-visible clusters as a conservative false positive; it does not require exact GPU/CPU set equality. The CPU flat and hierarchy oracle sets are compared exactly before GPU validation. Tests also exercise repeated-frame state reuse, scene-transform rebuild, frustum-edge and near-plane camera cases, and actual presented pixels.

## Verification

- CMake reconfigured the existing build tree without deleting it.
- Full Debug build: passed with serialized MSBuild `/m:1`.
- Full Release build: passed with serialized MSBuild `/m:1`.
- Final Debug CTest: 36 registered, 35 enabled passed, 0 failed; `rhi_vulkan_igpu` is disabled.
- Final Release CTest: 36 registered, 35 enabled passed, 0 failed; `rhi_vulkan_igpu` is disabled.
- `renderer_gpu_culling_d3d12`, `renderer_gpu_culling_vulkan`, RHI D3D12/Vulkan, CPU culling, hierarchy, cluster-builder, and all CPU LOD/spatial-LOD tests passed in the final run. An intermediate CTest run caught `black_mesh_recursive_spatial_lod` failing while separate uncommitted CPU LOD code was being updated; after that existing worktree update, the final Debug/Release rebuild and CTest passed 35/35 enabled tests. No files in that subsystem were changed by this Spike C audit.
- GPU integration tests verify actual native dispatch and indirect execution, one-sided no-false-negative CPU-oracle validation, repeated-frame transitions, transform rebuild, and non-empty presented pixels.
- CPU adversarial tests cover tangent/boundary cases, degenerate geometry, disconnected clusters, large finite coordinates, invalid/non-finite planes and bounds, invalid hierarchy spans, and transactional failure. GPU integration covers frustum-edge and near-plane intersections on valid clustered geometry. No GPU HZB edge tests exist because HZB is not implemented.

## Release CPU reference benchmark

Three independent process blocks; each uses 3 warmup pairs and 15 measured paired rounds per fanout, alternates flat/hierarchy order, and rotates fanout order. Workload: 512×512 grid, 524,288 source triangles, 16,384 lossless leaves, 23 visible clusters. Values below are the median of the three block p50s; max is the largest sample maximum across the three blocks (45 measured samples per fanout).

| Fanout | Flat p50 (ms) | Flat max (ms) | Hierarchy p50 (ms) | Hierarchy max (ms) | Paired hierarchy/flat p50 | Node tests | Rejected nodes | Leaf tests | Rejected leaves |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 2 | 0.1699 | 0.5042 | 0.0286 | 0.0419 | 0.1605 | 545 | 243 | 60 | 16,361 |
| 3 | 0.1703 | 0.2415 | 0.0307 | 0.0436 | 0.1718 | 528 | 318 | 102 | 16,361 |
| 4 | 0.1702 | 0.1881 | 0.0297 | 0.1126 | 0.1739 | 433 | 290 | 140 | 16,361 |
| 8 | 0.1702 | 0.1964 | 0.0353 | 0.0455 | 0.2038 | 381 | 291 | 336 | 16,361 |
| 16 | 0.1699 | 0.2082 | 0.0543 | 0.1390 | 0.3188 | 373 | 306 | 688 | 16,361 |

On this high-rejection CPU fixture, fanout 2 is fastest; fanout 16 minimizes node count but increases leaf tests and traversal time. Keep the existing default fanout 4 until representative mixed geometry is measured.

Raw output: `docs/benchmarks/2026-11-16-black-mesh-spike-c-cpu.txt`.

## Release GPU fanout benchmark

Three alternating/rotating run blocks per backend; every fanout has 5 warmup frames and 15 measured frames per block (45 raw measured samples per fanout/backend). Workload: 256×256 grid, 131,072 source triangles, 2,048 clusters, 240 visible and 1,808 rejected (88.3% rejected). The table reports p50/max across all 45 raw samples. CPU frame is `Renderer::Render` wall time; CPU indirect record is the time around the `DrawIndexedIndirect` recording call. GPU compute covers all hierarchy-level dispatches plus leaf culling; GPU indirect is the indexed-indirect execution interval; GPU frame is the whole command-list interval.

| Backend | Fanout | Nodes / hierarchy dispatches | Visible / rejected nodes | CPU frame p50/max (ms) | CPU indirect record p50/max (µs) | GPU compute p50/max (µs) | GPU indirect p50/max (µs) | GPU frame p50/max (µs) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| D3D12 | 2 | 2,047 / 11 | 291 / 1,756 | 0.5097 / 6.0332 | 2.2 / 28.3 | 32.768 / 37.888 | 21.504 / 23.552 | 76.800 / 87.040 |
| D3D12 | 4 | 683 / 6 | 111 / 572 | 0.5153 / 10.3056 | 2.1 / 6.9 | 20.480 / 23.552 | 21.504 / 27.648 | 65.536 / 75.776 |
| D3D12 | 8 | 293 / 4 | 49 / 244 | 0.4302 / 5.6970 | 2.1 / 5.5 | 15.360 / 18.432 | 22.528 / 30.720 | 59.392 / 79.872 |
| D3D12 | 16 | 137 / 3 | 29 / 108 | 0.4665 / 5.6633 | 2.1 / 29.4 | 12.288 / 14.336 | 21.504 / 41.984 | 57.344 / 77.824 |
| Vulkan | 2 | 2,047 / 11 | 291 / 1,756 | 0.5695 / 7.4872 | 0.6 / 2.0 | 35.968 / 44.832 | 20.960 / 23.136 | 89.664 / 140.448 |
| Vulkan | 4 | 683 / 6 | 111 / 572 | 0.5284 / 4.3122 | 0.3 / 7.4 | 22.880 / 62.848 | 21.120 / 23.296 | 76.512 / 113.920 |
| Vulkan | 8 | 293 / 4 | 49 / 244 | 0.5915 / 4.5657 | 0.7 / 1.9 | 18.368 / 58.016 | 21.216 / 27.584 | 75.872 / 115.424 |
| Vulkan | 16 | 137 / 3 | 29 / 108 | 0.5512 / 6.6844 | 0.6 / 1.6 | 15.808 / 47.456 | 21.216 / 23.392 | 69.888 / 105.248 |

Fanout 2→16 reduced the measured GPU-compute p50 by 62.5% on D3D12 and 56.1% on Vulkan for this fixture; whole-command-list GPU-frame p50 fell 25.3% and 22.1%, respectively. The GPU indirect-draw interval stayed near 21–22 µs across fanouts. These are absolute costs and fanout sensitivity, **not** a GPU-culling speedup: there is no direct/no-culling baseline, no compacted visible list, and the fixture is a regular grid with a high rejection rate. CPU frame maxima contain millisecond outliers and should not be read as GPU stalls. No VRAM delta was measured.

Raw samples: `docs/benchmarks/2026-11-16-black-mesh-spike-c-gpu-d3d12.txt` and `docs/benchmarks/2026-11-16-black-mesh-spike-c-gpu-vulkan.txt`.

## Depth-pyramid/HZB contract — design only, not implemented

The current `PerspectiveFovRH` maps near depth to 0 and far depth to 1. D3D12/Vulkan depth attachments clear to 1.0 and use a LESS depth comparison: this is **forward-Z**. Any future HZB must therefore use a **maximum-depth reduction** pyramid. A candidate is occluded only when its nearest projected depth is strictly farther than the maximum depth of every HZB texel overlapped by its conservative screen rectangle, plus a scale-aware depth epsilon. Expand the projected rectangle conservatively (at least one pixel for raster/rounding uncertainty); choose a mip where the rectangle covers no more than 2×2 texels and sample every overlapped texel, not just the corners. A clear-depth value of 1.0, invalid sample, or out-of-screen uncertainty must leave the candidate visible.

Bounds crossing the near plane, with clip-space w ≤ 0, or with a non-finite/unbounded projection must bypass occlusion and remain visible. Odd-sized mip levels must max-reduce every valid child texel; non-square and 1×N/N×1 levels must preserve complete coverage. The first implementation should use a **same-frame** depth pyramid built after an opaque depth prepass and before cluster culling. Do not consume previous-frame HZB until conservative reprojection and invalidation are proven. Camera cuts, projection/FOV changes, viewport resize, depth-convention changes, invalid motion, and dynamic-occluder/disocclusion uncertainty invalidate temporal history and must fail open (visible).

This contract is not executable yet: the current compute RHI exposes storage-buffer bindings but no sampled-texture/image binding; the renderer's depth texture is only an attachment; Frame Graph v0.3 is texture-only and has no buffer hazard/lifetime model. HZB requires sampled depth/image descriptors, a depth prepass and graph dependency, pyramid storage/read transitions, and tests for the edge cases above. No depth-pyramid correctness or performance claim is made.

## Remaining work

1. Add a direct/no-culling baseline and compare CPU/GPU/end-to-end costs on multiple spatial distributions and visible ratios.
2. Compare level-synchronous dispatch with a compacted visible frontier/hybrid traversal; preserve exact CPU flat/hierarchy oracle agreement, one-sided GPU no-false-negative validation, and overflow diagnostics.
3. Implement typed FrameGraph buffer resources and sampled/storage texture descriptors before HZB; add the same-frame forward-Z max-pyramid path under the contract above.
4. Add HZB edge-case tests, temporal invalidation/reprojection tests, and near-plane fail-open tests before enabling occlusion.
5. Measure actual resource allocation/VRAM and longer in-flight lifetime/teardown stress; no memory saving is claimed.
6. Extend beyond the current single aggregate vertex-color mesh/one draw to material/mesh metadata, production assets, streaming/residency, and the ≥10M-triangle no-manual-LOD gate.

## Worktree status

Repository: `C:\Users\kiacoder\black-engine`; branch `main`; HEAD remains `441d20135a35c2d4bc8b49ee4769976cc4416a35`. The working tree contains broad uncommitted Black-Mesh, RHI, shader, hierarchy, and CPU LOD changes; they were preserved. This audit did not reset, clean, checkout over changes, commit, or push. Build/test logs are under the ignored `build/` directory. The benchmark logs and handoff remain untracked until reviewed.

## 2026-11-16 independent audit addendum

- Re-opened the actual RHI v2.1, Frame Graph v0.3, renderer, shader, and Spike-B hierarchy contracts. The chosen path is consistent with the available APIs: the renderer repacks the immutable one-parent Spike-B tree root-to-leaf, dispatches one node kernel per depth, and then runs a leaf kernel. `StorageReadWrite` same-state transitions provide D3D12 UAV barriers and Vulkan compute-to-compute memory dependencies between levels; arguments transition from storage-write to indirect-argument; validation readback transitions through copy-source/copy-destination and host-read after the exact submission fence. Frame Graph v0.3 remains texture-only, so buffer hazards are explicitly owned by the RHI rather than duplicated in the graph.
- Hardware re-check: `nvidia-smi` reports the RTX 4060 Laptop GPU (8,188 MiB, driver 596.49); `vulkaninfo --summary` enumerates the discrete NVIDIA adapter and the Intel UHD iGPU. The benchmark source explicitly calls `SetGpuHint("nvidia")` for both D3D12 and Vulkan.
- Independently parsed the two raw GPU files: 180 samples/backend (45 per fanout). Recomputed p50/max values match the table. The GPU fixture is 131,072 triangles/2,048 clusters, with 240 GPU-visible and 1,808 rejected commands; fanout 2/4/8/16 uses 12/7/5/4 total dispatches (hierarchy levels plus leaf). The CPU reference file contains three independent blocks × 15 paired observations per fanout; the table now includes both flat and hierarchy maxima.
- Reconfigured CMake and reran serialized Debug and Release builds; both succeeded. The final full CTest run has 36 registered / 35 enabled tests, with all 35 passing in both configurations and `rhi_vulkan_igpu` disabled. An earlier run during active recursive spatial-LOD edits failed that one test (Debug level 1 / parent 9; Release level 2 / parent 9); the existing CPU LOD work was updated afterward, and the final rerun is green. This audit did not edit that subsystem. The four focused Spike C tests (`black_mesh_hierarchy`, `black_mesh_culling`, `renderer_gpu_culling_d3d12`, `renderer_gpu_culling_vulkan`) pass in both configurations.
- `git diff --check` exits 0. Git reports only LF-to-CRLF working-copy notices; no whitespace errors. HEAD is unchanged, worktree remains uncommitted, and nothing was pushed.
