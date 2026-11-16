# BLACK ENGINE — HANDOFF 2026-11-16 — BLACK-MESH GEOMETRIC ERROR FOUNDATION

> This is the latest Black-Mesh CPU LOD handoff. It supersedes the 2026-11-15 LOD-1 handoff for current implementation status; it does not claim parent-mesh generation, automatic runtime LOD, or a completed Nanite-equivalent system.

## Repository and preservation

- Repository: `C:\Users\kiacoder\black-engine`
- Branch: `main`
- HEAD remains `441d201 Complete Black-Mesh GPU hierarchy and RHI campaign`.
- No commit was created and nothing was pushed.
- The pre-existing modified files `docs/BACKEND_OPEN_TASKS.md`, `research/19-competitor-cheat-codes-unity-godot-unreal.md`, and `research/README.md` were preserved; this campaign did not edit them.
- The CMake additions and Black-Mesh source/tests/docs described below are this campaign's uncommitted work.

## Implemented CPU foundation

### QEM simplification prototype

- `engine/black_mesh_simplification.{h,cpp}`
- `tests/black_mesh_simplification_tests.cpp`
- `tools/benchmark/black_mesh_simplification_spike.cpp`

Deterministic area-weighted face-plane quadrics; endpoint-only collapse; stable candidate ordering; 4,096-triangle cap; open-boundary locking; manifold link/vertex checks; local flip/area and duplicate-face rejection; disjoint one-ring batches; compaction. Current attributes are position and color only. It is not a production asset simplifier.

Release synthetic grid benchmark: 1,152 triangles to 576 (50%); seven measured runs after warmup, p50 21.80 ms and p95 23.62 ms. CPU-only synthetic measurement, not a game-scene or GPU result.

### CPU projected-error / hysteresis selector

- `engine/black_mesh_lod_selection.{h,cpp}`
- `tests/black_mesh_lod_selection_tests.cpp`

Projects a caller-supplied conservative world-space error using FOV, viewport height, bounds distance/radius, and near-plane clamping. Separate refine/coarsen thresholds prevent threshold chatter. It does not calculate error, traverse geometry, select real parent/child payloads, or affect the renderer.

### Conservative mesh-to-mesh geometric error evaluator

- `engine/black_mesh_geometric_error.h`
- `engine/black_mesh_geometric_error.cpp`
- `tests/black_mesh_geometric_error_tests.cpp`

The evaluator computes a conservative upper bound on the symmetric Hausdorff distance between two piecewise-linear triangle surfaces:

1. Uniformly subdivide every source triangle into four children per level.
2. At every leaf triangle, compute exact point-to-triangle closest distances for its three vertices against every target triangle.
3. For each direction, add the maximum leaf-subtriangle diameter to the maximum sampled distance.
4. Repeat in reverse and take the larger directional bound.

Why this is conservative: distance to a nonempty closed target surface is 1-Lipschitz. Every point in a leaf triangle lies within that triangle's diameter of at least one of its vertices. Therefore the maximum sampled vertex distance plus the maximum leaf diameter bounds every point in that source surface. Applying the same argument in both directions bounds symmetric Hausdorff distance.

Current limits:
- Brute-force point-to-triangle scans; intended for small offline cluster groups, not per-frame evaluation.
- Default maximum 128 triangles per mesh, subdivision depth 3, and 8,000,000 point/triangle tests. Hard validation limits: 256 triangles and depth 5, with a caller-configurable work budget.
- The bound is conservative and can be loose. The current implementation does not provide a BVH or large-mesh acceleration.
- Position geometry only; material, normal, UV, skinning, deformation, and shared-boundary semantics are not represented.
- It bounds the geometric surfaces supplied; it does not prove parent-group coverage or source-triangle ownership.

Curved fixture result (subdivided octahedral sphere simplified from 128 to 64 triangles, evaluator depth 2):
- Conservative symmetric upper bound: **0.523538 mesh-space units**.
- Maximum subdivision-sample distance: **0.200789 mesh-space units**.
- A separate vertex-only symmetric sample diagnostic reported 0.195551 mesh-space units.
- The conservative result is not the actual error value; it is a safe upper bound under the stated geometric assumptions.

## Verification

Focused CTest in both configurations:
- Debug: `black_mesh_clusters`, `black_mesh_hierarchy`, `black_mesh_simplification`, `black_mesh_geometric_error`, `black_mesh_lod_selection` — **5/5 passed**.
- Release: same five tests — **5/5 passed**.
- Release geometric-error test reports the 0.523538 upper bound and 0.200789 sampled maximum.
- Builds were serialized with MSBuild `/m:1`.
- Full engine CTest was not rerun. No GPU, renderer, large-scene, or stress tests were run.

## Still not implemented

- No simplified parent clusters or parent representation payloads.
- No parent-child refinement links or multi-level LOD hierarchy.
- No integration between simplifier, error evaluator, cluster builder, or selector.
- No runtime representation selection, GPU traversal changes, or visible camera-driven detail changes.
- No production attribute/material/boundary contract.
- No 10M-triangle proof, performance, VRAM, or streaming evidence.

## Next milestone

Build a deterministic CPU parent-representation generator for bounded child groups. It must:
1. define and preserve exact source/refinement ownership;
2. preserve disconnected components and cluster boundaries;
3. retain the current explicit position/color limitations rather than pretending to support absent attributes;
4. simplify and re-cluster parent payloads;
5. compute the conservative geometric upper bound for each parent versus its represented source surface;
6. validate bounds, ranges, nonempty output, deterministic output, refinement coverage, and work-budget failure behavior.

Only after one complete source mesh has a valid multi-level CPU hierarchy should the screen-space selector be connected. Renderer/GPU integration remains later.

## Laptop safety and execution

The workstation reconnected successfully after the previous remote timeout. CPU-only focused builds/tests ran serially. No full renderer or GPU stress campaign was started. No crash was observed. Keep future work single-job and bounded; the geometric-error evaluator's brute-force work cap must remain enforced.
