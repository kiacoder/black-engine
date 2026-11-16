# BLACK ENGINE — HANDOFF 2026-11-16 — RECURSIVE SPATIAL LOD

> This milestone advances Black-Mesh from one spatial parent-generation layer to a recursively merged multi-level CPU spatial hierarchy. It is still offline CPU geometry preprocessing, not runtime renderer LOD or Nanite parity.

## Repository and preservation
- Repository: `C:\\Users\\kiacoder\\black-engine`; branch `main`.
- No commit, push, reset, clean, stash, or checkout.
- Existing user/prior-agent working-tree changes preserved.
- All changes remain uncommitted.

## New implementation
Files:
- `engine/black_mesh_recursive_spatial_lod.h/.cpp`
- `tests/black_mesh_recursive_spatial_lod_tests.cpp`

Related changes:
- `black_mesh_simplification.{h,cpp}`: optional input/output per-triangle ancestry propagation through QEM collapses. A face removed by a collapse transfers its ancestry to a deterministic adjacent surviving face; source ancestry is never silently dropped. Input ancestry must be sorted, unique per face, and globally disjoint.
- `black_mesh_parent_representation.{h,cpp}`: accepts optional source-triangle ancestry and stores parent-triangle ancestry.
- `black_mesh_spatial_lod.{h,cpp}`: accepts ancestry to pass through each spatial parent builder and reports parent-build diagnostics.
- CMake registers the new library/test.

## Recursive spatial algorithm
1. Build a lossless base cluster set. The default recursive-spatial leaf granularity is one triangle because the current Morton cluster builder may group disconnected triangles; the spatial builder rejects disconnected atomic clusters rather than assuming connectivity. Larger clusters are accepted only when proven connected.
2. Build multiple edge-connected spatial parent groups under a bounded triangle budget.
3. Simplify each group independently, preserving shared boundary edges and exact seam endpoint positions.
4. Weld parent meshes into one global next-level mesh by exact position. If vertices at a weld position have incompatible colors, fail rather than inventing an attribute merge.
5. Carry original-source triangle ancestry through simplification and welding. Collapsed faces transfer their ancestry to an adjacent surviving face; the hierarchy validator requires every original source triangle to have exactly one owner at every generated level.
6. Re-cluster the merged level and repeat. The parent-group budget grows at coarser levels, up to the 256-triangle offline builder ceiling, allowing the hierarchy to converge toward a root group.
7. Accumulate a conservative hierarchy error as the previous cumulative bound plus the maximum local parent error at the current level, rounded outward.

The hierarchy retains base geometry, each merged mesh/cluster set, group child-cluster references, per-triangle original-source ancestry, and cumulative mesh-space error.

## Verified fixture and results
Synthetic 16×8-cell grid:
- Base: **256 triangles**.
- Spatial LOD 1: **144 triangles**, 8 independent parent groups.
- Spatial LOD 2: **86 triangles**, 1 coarse root group.
- Final cumulative conservative geometric-error upper bound: **2.90139 mesh-space units**.
- Both levels preserve complete, non-overlapping original triangle ancestry.
- Exact position seam welding; incompatible colors fail closed.
- Merged output checks triangle validity and edge incidence ≤2.
- Deterministic repeated builds produce identical meshes and ancestry.
- Independent validator checks base/merged cluster coverage, immediate-child cluster coverage exactly once, triangle-count reduction, manifold edge incidence, ancestry ownership exactly once, and cumulative error monotonicity.
- Invalid options leave prior output unchanged.

## Verification (2026-11-16)
- Full Debug build: passed, serialized MSBuild `/m:1`.
- Full Debug CTest: **35/35 enabled passed**, 36 registered; `rhi_vulkan_igpu` remains intentionally disabled for the documented Intel driver crash.
- Full Release build: passed, serialized MSBuild `/m:1`.
- Full Release CTest: **35/35 enabled passed**, same one disabled test.
- New recursive spatial LOD test passes in both configurations; focused related tests pass.
- D3D12/Vulkan renderer GPU-culling and RHI suites also passed in the full runs.

## Explicit limitations — do not overclaim
- Offline CPU generation only; no renderer integration, camera-driven selection, GPU hierarchy traversal of these parent nodes, or GPU rasterization.
- The simplifier and geometric evaluator are deliberately bounded to small groups (maximum 256 triangles for this path); this is not yet a large production asset builder.
- Current vertex format is position + color only. Normals, tangents, UVs, materials, skinning, deformation, and per-corner attributes are not supported.
- The default one-triangle leaf granularity is correctness-first and not a scalable final clustering policy. A connected-component-aware cluster builder is needed to restore useful cluster sizes without rejecting disconnected Morton clusters.
- Exact position welding requires compatible vertex colors; unsupported attribute discontinuities are rejected.
- Edge-incidence validation is not a complete proof of vertex-manifoldness, winding consistency, or mixed-LOD crack freedom.
- Same-level seams are preserved. **Mixed-LOD neighbor transitions, T-junction elimination, stitching/morphing, and temporal popping remain open.**
- Per-triangle ancestry records source lineage/coverage; it is not a claim that each simplified triangle geometrically corresponds to only one original triangle.
- No 10M-triangle test, production scene, GPU-time, VRAM, or performance improvement claim.

## Next engineering gate
Implement mixed-LOD transition correctness: build adjacent regions at different levels, detect T-junctions and unmatched boundary segments, and generate a deterministic crack-free stitch/refinement policy. Validate pixels/geometry against a high-resolution reference before camera-driven selection or renderer integration.

---
