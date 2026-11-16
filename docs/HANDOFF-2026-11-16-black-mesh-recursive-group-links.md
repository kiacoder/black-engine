# BLACK ENGINE ? HANDOFF 2026-11-16 ? RECURSIVE SPATIAL GROUP LINKS

> Recursive spatial LOD now exposes an explicit cross-level parent/child group graph derived from exact original-triangle ancestry. This is a CPU hierarchy contract; camera selection and renderer consumption remain open.

## Implementation

- engine/black_mesh_recursive_spatial_lod.h/.cpp
  - RecursiveSpatialLodGroupLink records child level/group and parent level/group.
  - BuildRecursiveSpatialLodGroupLinks validates that every level's groups partition the original source-triangle ancestry exactly once.
  - It derives each group's source coverage from parentTriangleSourceIds, not representedSourceTriangleIds. The latter are in the immediately previous input mesh's triangle index space at coarser levels and are not globally comparable.
  - Every fine group must be wholly contained in exactly one group at the next coarser level.
  - A child group split across multiple coarser parents is rejected as nonNestedGroups.
  - Every coarser group must receive at least one child group.
  - Link output is transactional.
  - The algorithm keeps only two per-triangle owner arrays at a time and derives child?parent mapping in one pass over source triangles.
- tests/black_mesh_recursive_spatial_lod_tests.cpp
  - The 256 ? 144 ? 86 fixture builds eight LOD1 groups and one LOD2 root.
  - All eight fine groups map to the single coarse root.
  - A synthetic corrupted hierarchy splits one fine group's ancestry across two coarse groups; the builder rejects it and preserves the previous output.

## Verification

- Debug: black_mesh_recursive_spatial_lod passed.
- Release: black_mesh_recursive_spatial_lod passed.
- Target builds serialized with MSBuild /m:1.
- Fixture remains 256 ? 144 ? 86 triangles; 8 groups ? 1 root; cumulative conservative error 2.90139 mesh units.
- No full-project build/full CTest, GPU workload, or production-asset test was run in this milestone.

## Limits / next gate

- This creates exact nested region ownership, but does not yet choose a runtime frontier.
- It does not yet enforce neighbor LOD balance across multiple coarse roots, apply seam stitching to a selected frontier, or produce GPU submission data.
- Current parent geometry and ancestry remain position/color only; normals, tangents, UVs, materials, skinning, and deformation remain open.
- The recursive builder still uses Morton base clustering and connected clustering for merged levels; connected base ingestion needs tail-cluster rebalancing and compactness-aware group growth.

Next gate: implement a camera-driven, hysteretic frontier selector over this group graph, prove exact one-time source coverage for every selected frontier, enforce neighbor balance, and connect the selected cluster payloads to renderer submissions.
