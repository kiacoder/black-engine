# BLACK ENGINE ? HANDOFF 2026-11-16 ? CPU MIXED-LOD FRONTIER

> The CPU reference path now builds nested spatial regions, selects a view-dependent mixed-LOD frontier with hysteresis, enforces 2:1 neighbor balance, identifies mixed-level seams, and applies the seam stitcher transactionally. This is not yet the GPU/runtime renderer path.

## Implemented

### 1. Source-topology adjacency

- RecursiveSpatialLodHierarchy stores three original-source triangle neighbors per triangle (one slot per source edge; UINT32_MAX denotes a boundary).
- Adjacency is built from original vertex-index edge incidence, rejects degenerate/non-manifold source topology, and is revalidated against the source mesh.
- This preserves topological identity; it does not weld coincident-but-disconnected surfaces by position.

### 2. Cross-level region links

- BuildRecursiveSpatialLodGroupLinks derives child?parent group links from original source ancestry.
- It validates exact one-time source coverage at each level and rejects a child region split across multiple coarser parents.
- The implementation uses the union of parentTriangleSourceIds, not representedSourceTriangleIds, because the latter changes index space at coarser levels.

### 3. View-dependent frontier selection

- SelectRecursiveSpatialLodFrontier accepts per-group camera distance, bounds radius, vertical FOV, viewport height, near plane, and a conservative world transform scale bound.
- It computes group-path accumulated error by adding each group's local simplification error to the maximum inherited child-path error. This avoids using the worst level-wide error for every group.
- It applies the existing projected-error hysteresis thresholds to choose parent or children.
- It verifies that the selected frontier covers every original source triangle exactly once.

### 4. 2:1 neighbor balance

- The selector compares selected group levels across original source-triangle adjacency.
- If adjacent selected regions differ by more than one level, the coarser group is refined to its children; those children are themselves evaluated against their view/state.
- It repeats until the frontier is balanced or fails closed.
- The result reports the final maximum neighbor-level delta and each mixed-level seam as a pair of frontier indices plus the shared source-edge count.

### 5. Selected-frontier seam application

- StitchRecursiveSpatialLodFrontier copies the selected parent meshes in frontier order, applies every reported mixed-level seam through StitchLodBoundaries, and publishes the full mesh array only if every seam succeeds.
- It rejects invalid frontier/seam references and unbalanced selections.
- The synthetic end-to-end test selects a mixed frontier, finds one shared source edge, inserts the missing coarse-side boundary vertex, and reduces T-junction count from 1 to 0.

### 6. Renderer-ingestible frontier mesh

- MergeRecursiveSpatialLodFrontierMeshes merges the stitched selected patches into one indexed MeshData in frontier order, preserving duplicated but position-matched seam vertices.
- The merged payload is validated by the existing BuildClusters and BuildClusterHierarchy functions, the same CPU preparation path used by the Renderer GPU-culling scene upload.
- The renderer GPU-culling integration test wraps the merged MeshData in a Scene MeshInstance and renders this exact CPU-selected frontier through the existing D3D12 GPU cluster-culling and indirect-draw path. The CPU visibility oracle passes in both Debug and Release.

## Verification

- Real generated 256 ? 144 ? 86 hierarchy:
  - eight LOD1 groups map to one LOD2 root;
  - high projected error selects all eight fine groups;
  - low projected error plus children-current state coarsens to the root.
- Synthetic three-level balancing:
  - a coarse LOD3 region remains selected while its sibling refines to LOD1;
  - adjacency forces the coarse region to LOD2;
  - final maximum neighbor level delta is 1;
  - one mixed-level seam is reported and stitched.
- Invalid/non-nested links and invalid seam references reject transactionally.
- Focused Debug tests: black_mesh_clusters, black_mesh_recursive_spatial_lod, black_mesh_spatial_lod, renderer_gpu_culling_d3d12 ? 4/4 passed.
- Focused Release tests: same four tests ? 4/4 passed.
- Builds serialized with MSBuild /m:1.
- The merged frontier mesh passes BuildClusters and BuildClusterHierarchy and was rendered through D3D12 GPU culling in Debug and Release. Full-project Debug/Release builds passed; full CTest was not rerun after this wave. No large GPU stress or production-asset test was run.

## Limits ? do not overclaim

- This is a CPU reference selector/stitcher. It currently scans source-triangle coverage and adjacency for frontier validation/balancing; it is not a production 10M-triangle per-frame traversal.
- The renderer does not yet choose this frontier itself or consume selector state directly; CPU selection still happens before Scene submission. The exact selected payload has been rendered through D3D12 GPU culling/indirect draw, but Vulkan/other backend validation and GPU-driven hierarchy traversal, visible-frontier compaction, and frame-to-frame GPU state remain open.
- The seam stitcher is limited to straight/collinear shared boundaries and current position/color attributes. Curved/non-coplanar boundaries, normals/tangents/UVs/material seams, skinning, deformation, and morphing remain open.
- Connected clustering is used for recursive merged levels; base/source ingestion remains on the Morton builder because some connected base partitions are too skinny for the current boundary-preserving QEM reducer.
- No production asset, 10M-triangle scalability, streaming, or Nanite parity claim is made.

Next gate: replace the CPU frontier walk with a GPU-resident cluster hierarchy traversal, compact visible selected clusters, connect transition seams to a GPU-safe boundary/morph strategy, and verify the actual renderer on large real assets.
