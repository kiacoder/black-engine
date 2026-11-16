# BLACK ENGINE ? HANDOFF 2026-11-16 ? CONNECTED CLUSTER CONSTRUCTION

> A deterministic topology-aware cluster builder is implemented and integrated into recursive merged LOD levels. It reduces the one-triangle cluster explosion at higher levels. Source/base clustering still uses the existing Morton builder; full ingestion integration remains open.

## Implementation

- engine/black_mesh_clusters.h/.cpp
  - New BuildConnectedClusters API.
  - Builds triangle edge incidence, rejects non-manifold source edges, and derives deterministic triangle adjacency.
  - Uses Morton-ranked seeds/frontier ordering when spatialSort is enabled, then bounded adjacency growth.
  - Emits edge-connected, lossless clusters with the same local uint16 indices, AABBs, spheres, max-edge metrics, and zero geometric error as the existing builder.
  - Output is transactional; validation failures preserve the caller's previous output.
- engine/black_mesh_recursive_spatial_lod.cpp
  - The original source mesh still uses BuildClusters for base input.
  - Every recursively merged level now uses BuildConnectedClusters before the next spatial-parent generation.
  - This prevents the Morton builder from producing disconnected clusters in recursive merged levels.
- tests/black_mesh_clusters_tests.cpp
  - Verifies deterministic output, exact one-time triangle coverage, per-cluster triangle budgets, edge-connectedness, lossless metadata, disconnected islands emitted as separate clusters, and non-manifold rejection with prior-output preservation.
- tests/black_mesh_recursive_spatial_lod_tests.cpp
  - Verifies recursive merged levels use bounded connected clusters and avoid one-triangle cluster explosion.

## Verified recursive fixture

With connected clustering on merged levels:
- Base: 256 triangles.
- LOD 1: 144 triangles, 8 spatial parent groups.
- LOD 2: 86 triangles, 1 root group.
- Cumulative conservative error upper bound: 2.90139 mesh-space units.
- Debug recursive executable prints the same fixture and passes hierarchy/ancestry/determinism/transactional validation.

## Important boundary of the result

Several integration experiments showed why connected clustering cannot yet replace the base Morton path globally: some small/skinny connected partitions leave a parent group with too few interior vertices for the current boundary-preserving endpoint QEM simplifier to reach its requested reduction. Those failures were not waived. The current verified hybrid is:
- Base/source clustering: existing Morton BuildClusters, then strict connectedness validation by spatial parent grouping.
- Recursive merged levels: BuildConnectedClusters.

This is a meaningful improvement, but not yet the final scalable asset clusterer. Tiny tail-cluster rebalancing, compactness-aware group growth, connected base ingestion across arbitrary meshes, production asset coverage, and large-mesh preprocessing benchmarks remain open.

## Verification

- Debug focused tests: black_mesh_clusters, black_mesh_recursive_spatial_lod, black_mesh_spatial_lod ? 3/3 passed.
- Release focused tests: same three tests ? 3/3 passed.
- Target builds serialized with MSBuild /m:1.
- No full-project build/full CTest, GPU stress, or production-asset test was run in this milestone.

Next gate: improve connected partition balancing and spatial parent-group compactness so base/source ingestion can use connected clusters without creating unsimplifiable skinny groups; validate on non-planar and production-scale meshes.
