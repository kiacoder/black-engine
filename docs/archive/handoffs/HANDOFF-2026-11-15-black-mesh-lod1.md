# BLACK ENGINE — HANDOFF 2026-11-15 — BLACK-MESH CPU LOD-1 PROTOTYPE

> Follow-on handoff to `HANDOFF-2026-11-15-closeout.md`. This records the first CPU simplification implementation. It does not supersede the full Black-Mesh product vision or claim automatic runtime LOD.

## Repository and preservation

- Repository: `C:\Users\kiacoder\black-engine`
- Branch: `main`
- HEAD at start and end: `441d201 Complete Black-Mesh GPU hierarchy and RHI campaign`.
- No commit was created.
- Three pre-existing modified files were preserved and not edited by this campaign:
  - `docs/BACKEND_OPEN_TASKS.md`
  - `research/19-competitor-cheat-codes-unity-godot-unreal.md`
  - `research/README.md`
- The prior research file `research/20-black-mesh-continuous-lod.md` was created in this campaign and updated with implementation evidence.
- New source/test/benchmark files are untracked until intentionally added to a future commit.

## Implemented

A first-party CPU-only QEM endpoint-collapse simplification prototype was added:

- `engine/black_mesh_simplification.h`
- `engine/black_mesh_simplification.cpp`
- `tests/black_mesh_simplification_tests.cpp`
- `tools/benchmark/black_mesh_simplification_spike.cpp`
- `CMakeLists.txt` registers the library, test, and Windows benchmark target.

The simplifier:
- Uses deterministic area-weighted face-plane quadrics, accumulated across accepted collapses, and stable candidate ordering.
- Is hard-capped at 4,096 input triangles per call.
- Locks open-boundary vertices by default.
- Rejects non-manifold edges and disconnected/bow-tie vertex links.
- Enforces an edge-collapse link condition.
- Checks local face orientation/area and rejects duplicate output faces.
- Uses batches of collapses with disjoint one-ring neighborhoods.
- Compacts unused vertices and indices.

It operates only on today's `MeshVertex` position/color layout. Color is averaged at collapse; positions are retained at one existing endpoint. It does not handle normals, tangents, UVs, material identity, skinning, deformation, or progressive boundary representations.

## Verification

- Release build of `black_mesh_simplification_tests`: passed.
- Debug build of `black_mesh_simplification_tests`: passed.
- Debug and Release builds/tests for both `black_mesh_simplification_tests` and `black_mesh_lod_selection_tests`: passed.
- Focused Black-Mesh CPU CTest suites in both Debug and Release:
  - `black_mesh_clusters`: passed.
  - `black_mesh_hierarchy`: passed.
  - `black_mesh_simplification`: passed.
  - `black_mesh_lod_selection`: passed.
  - Result: 4/4 passed in each configuration.
- The simplification tests cover open-grid boundary preservation, exact planar surface-area preservation, no non-manifold output edges, deterministic output, a closed octahedron, a subdivided sphere, two disconnected closed components that must remain separate, a tetrahedron that must not collapse into duplicate faces, a strict QEM-cost cutoff, non-manifold edges, bow-tie vertex links, invalid indices, incomplete triangle lists, and degenerate triangles.
- A test-only closest-point-on-triangle reference measures bidirectional vertex-to-triangle sample deviation for the subdivided sphere: 0.195551 world units at the current 128-to-64 triangle reduction. This is a sampled quality diagnostic, **not** a continuous Hausdorff bound or conservative runtime LOD error.
- The full engine CTest suite was **not** rerun after this addition. No GPU tests, large-scene tests, or stress tests were run.

## CPU microbenchmark

Release synthetic planar grid, one warmup plus seven measured runs:
- Input: 1,152 triangles / 625 vertices.
- Output: 576 triangles / 337 vertices.
- Triangle reduction: 50%.
- p50: 21.80 ms.
- p95: 23.62 ms.

An initial serial-collapse version measured ~290 ms p50. A naive batch implementation that scanned the full mesh for each candidate regressed to ~619 ms. The current implementation indexes incident faces and validates local neighborhoods; the measured p50 is ~21.8 ms. These are small synthetic CPU-only results, not game-scene or GPU performance.

## Explicit non-claims

- QEM cost and maximum collapsed-edge length are **not** a conservative geometric/Hausdorff error bound.
- No simplified parent representation is stored in `HierarchyNode`.
- No parent clusters, refinement links, or multi-level simplification hierarchy have been implemented.
- A separate CPU screen-space projected-error and hysteresis selector now exists in `engine/black_mesh_lod_selection.{h,cpp}` with `tests/black_mesh_lod_selection_tests.cpp`; it accepts a caller-supplied conservative world-space error and does not derive one from QEM.
- The selector is not connected to mesh representations, hierarchy traversal, or the renderer. No visible camera-distance LOD change exists.
- This is a prototype, not production-ready Black-Mesh LOD.

## Laptop safety

All new verification was CPU-only and small. Builds were serialized with one MSBuild job. No GPU stress test, large triangle workload, or full renderer campaign was run. The machine had roughly 11.9 GiB free RAM at the last check; dedicated GPU memory use was under 1 GiB before the CPU-only checks.

## Next steps

1. Expand the test corpus to curved, faceted, disconnected, thin, and attribute-seam geometry.
2. Measure geometric deviation against a trusted CPU reference; do not use QEM cost as a runtime LOD error.
3. Compare the first-party QEM baseline against meshoptimizer as a research/build-time candidate while preserving the no-third-party-runtime rule.
4. Decide attribute, material, and boundary contracts before parent-cluster generation.
5. Build simplified parent representations with exact refinement relationships and conservative accumulated error.
6. Extend CPU geometry-quality fixtures and establish a clearly labelled sampled-deviation diagnostic; do not call sampled values conservative bounds.
7. Build parent representations with exact refinement relationships and a defensible conservative error contract. The CPU screen-space projection/hysteresis oracle already exists, but must remain disconnected until such an error is available.
8. Only then integrate GPU traversal and renderer selection.

See `research/20-black-mesh-continuous-lod.md` for the full design and references.
