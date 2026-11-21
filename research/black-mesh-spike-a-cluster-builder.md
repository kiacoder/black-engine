# Black-Mesh Spike A — deterministic cluster builder

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

**Date:** 2026-11-15
**Status:** Implemented and CPU-measured; not yet integrated into the renderer or .bsx asset pipeline.

## Question

Can a Black-native CPU builder turn an indexed triangle mesh into deterministic, bounded-size spatial clusters with conservative bounds, local 16-bit indices, and exact source-triangle preservation? What are the CPU and payload-memory costs of spatial ordering versus retaining source order?

## Contract and implementation

engine/black_mesh_clusters.{h,cpp} implements a lossless preprocessing step:

1. Validate indexed triangle-list shape, every index, and finite vertex positions.
2. Optionally compute triangle centroids and stable-sort by a 30-bit Morton code normalized to the mesh AABB.
3. Partition the resulting order into clusters of at most the configured triangle count (1–126).
4. Build a per-cluster vertex remap and emit cluster-local uint16 indices.
5. Emit AABB, AABB-centered conservative sphere, maximum triangle edge length, source triangle IDs, and geometricError = 0.

The zero error is exact because this spike does not simplify geometry. maxEdgeLength is a scale metric, not a simplification error. Triangle winding and source vertex attributes are preserved. Source-order mode is retained as an A/B control.

## Verification

- Debug and Release builds of black_mesh_clusters_tests passed.
- Tests cover deterministic Morton order, source-order mode, every source triangle appearing exactly once, index bounds, local remap correctness, winding/attribute preservation, AABB containment, finite sphere bounds, invalid index, NaN position, and invalid cluster limits.
- The builder is CPU-only and does not call a graphics API.

## Measurement method

Release build on the Windows reference host using MSVC 18.11. Procedural mildly displaced 256×256 grid: 66,049 source vertices and 131,072 triangles. Three warmup pairs and 15 measured pairs per cluster cap; source-order and Morton builds alternate order each pair. p50 is the median; max is the maximum of 15 observations, not a statistically stable p95 estimate. The paired ratio is the median of per-pair Morton/source elapsed-time ratios. Payload byte counts include emitted vertex and index arrays, but exclude cluster metadata, vector capacity slack, allocator overhead, and downstream GPU alignment. Raw captured output: docs/benchmarks/2026-11-15-black-mesh-spike-a.txt.

| Triangle cap | Clusters | Source p50 / max | Morton p50 / max | Paired Morton/source p50 | Source payload | Morton payload | Source / Morton vertex duplication |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 32 | 4,096 | 13.917 / 20.108 ms | 22.225 / 26.805 ms | 1.558× | 4,128,768 | 4,132,320 | 2.108× / 2.111× |
| 64 | 2,048 | 17.142 / 18.419 ms | 22.626 / 25.667 ms | 1.360× | 4,030,464 | 3,634,992 | 2.046× / 1.797× |
| 126 | 1,041 | 10.058 / 15.266 ms | 15.419 / 22.535 ms | 1.589× | 3,994,176 | 3,286,056 | 2.024× / 1.577× |

Source mesh vertex+index payload: **3,158,040 bytes**. Spatial sorting reduced duplication for 64-triangle clusters by about 12.2% relative to source order and for 126-triangle clusters by about 22.1%. The 126/Morton output payload was 3,286,056 bytes (about 4.1% above source payload) and used 1,041 clusters. Across all three paired configurations, Morton preprocessing took 1.36×–1.59× the source-order build time on this regular grid. This is a CPU preprocessing trade-off, not a GPU frame-time result.

## Verdict

**Spike A passes its functional question.** We have a deterministic, bounded, lossless cluster representation with validated conservative bounds and exact source mapping. Morton order meaningfully reduces per-cluster vertex duplication on this grid, especially at 126 triangles, but adds CPU build time. Source-order grouping is faster for this already-local regular grid. Keep the conservative 64-triangle default until GPU culling/indirect-draw measurements in Spike C establish the best cluster size; do not promote 126 as a universal optimum based on one synthetic grid.

The payload is not yet a net memory win: local vertex duplication outweighs the 16→32-bit index savings in all six cases. The next data-oriented improvement should test shared/global vertex storage or meshlet-style compression only after the GPU consumption contract is defined. No claim of LOD, simplification, GPU culling, frame-time improvement, or production asset integration is made.

## Next questions

- Spike B: how much does a bottom-up cluster DAG increase metadata/bytes, and what conservative error bound can be maintained for merges?
- Spike C: GPU culling and indirect draw cost, including cluster-size sensitivity and worst-case overhead.
- Before integration: define stable on-disk cluster/meshlet metadata in .bsx v2, keeping v1 compatibility explicit.
