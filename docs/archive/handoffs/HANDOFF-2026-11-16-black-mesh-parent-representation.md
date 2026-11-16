# BLACK ENGINE — HANDOFF 2026-11-16 — FIRST CPU PARENT REPRESENTATION

> Latest Black-Mesh CPU LOD handoff. This records one complete bounded parent-representation group builder. It does not claim a recursive multi-level hierarchy or automatic runtime LOD.

## Repository and preservation

- Repository: C:\Users\kiacoder\black-engine
- Branch: main
- HEAD: 441d201 Complete Black-Mesh GPU hierarchy and RHI campaign
- No commit or push was made.
- Pre-existing modified files preserved without edits: docs/BACKEND_OPEN_TASKS.md, research/19-competitor-cheat-codes-unity-godot-unreal.md, research/README.md.
- CMakeLists.txt, docs/CURRENT_STATUS.md, research/20-black-mesh-continuous-lod.md, and the new Black-Mesh files are this campaign's uncommitted changes.

## New implementation — CPU parent representation group

Files:
- engine/black_mesh_parent_representation.h
- engine/black_mesh_parent_representation.cpp
- tests/black_mesh_parent_representation_tests.cpp

BuildParentRepresentation takes the original source mesh, its lossless child ClusteredMesh, and a set of child cluster IDs. It:

1. canonicalizes and validates the child IDs;
2. validates each selected cluster's ranges, local indices, and source-triangle provenance;
3. rejects duplicate child IDs and overlapping source-triangle ownership;
4. reconstructs the exact represented source group from original source triangles, deduplicating original vertex IDs so cluster-local duplicate storage does not break shared topology;
5. runs the bounded QEM simplifier and requires the requested reduction target to be reached;
6. computes the conservative symmetric geometric-error upper bound against the reconstructed source group;
7. re-clusters the simplified parent geometry into bounded renderable clusters;
8. emits the sorted child-cluster relation, complete represented source-triangle ID set, parent cluster payload, simplification stats, and conservative error.

Output is transactional: failures leave the caller's existing output unchanged.

Verified fixture:
- Source: 128-triangle subdivided octahedral sphere.
- Lossless children: 4 clusters × 32 triangles.
- Parent target: 64 triangles (50% reduction).
- Parent output: 2 clusters × 32 triangles.
- Conservative geometric-error upper bound: **0.465322 mesh-space units**.
- Reversing the child input order produces identical parent payload, provenance, and error.
- Tests reject duplicate/out-of-range child IDs, corrupt child-local indices, overlapping source ownership, oversized groups, invalid source indices, and invalid options.

## Existing CPU components

- QEM endpoint-collapse simplifier: deterministic, area-weighted quadrics, open-boundary locking, manifold checks, local flip/duplicate-face rejection, bounded batches; position/color only.
- Conservative geometric-error evaluator: bidirectional point-to-triangle queries plus a proven Lipschitz covering-radius allowance. Brute-force and bounded to small offline groups. Its result is in source MeshData coordinate units, not world space; convert it conservatively through the object's linear transform before feeding the screen-space selector.
- CPU projected-error/hysteresis selector: consumes a caller-supplied conservative error; not connected to parent data or hierarchy traversal.
- Original lossless cluster builder and CPU hierarchy visibility oracle remain separate components.

## Verification

Focused CTest, serialized single-job builds:
- Debug: six tests passed — black_mesh_clusters, black_mesh_hierarchy, black_mesh_simplification, black_mesh_geometric_error, black_mesh_parent_representation, black_mesh_lod_selection.
- Release: same six tests passed.
- Result: **6/6 Debug and 6/6 Release**.
- Full engine CTest was not rerun. No GPU, renderer, large-scene, or stress tests were run.

## Remaining gaps — do not overclaim

- This creates one parent group, not a recursive multi-level hierarchy.
- There is no global scheduler/group partitioner that builds parent groups over an arbitrary mesh.
- Neighboring parent groups are not yet checked for compatible boundary levels or crack-free transitions.
- Current vertex attributes are position/color only; no normals, tangents, UVs, material IDs, skinning, or deformation.
- No production streaming/residency or missing-child fallback.
- Parent representation is not wired into BuildClusterHierarchy, the CPU selector, GPU traversal, or renderer. Camera movement still does not change rendered geometric detail.
- No 10M-triangle proof or performance/VRAM claims.

## Next milestone

Build a deterministic multi-level CPU hierarchy from bounded parent groups:
1. partition lossless clusters into disjoint, topology-aware child groups;
2. build parent groups with exact source ownership and conservative error;
3. recursively group parent representations while preserving provenance and accumulated error;
4. validate no orphaned or multiply-owned source triangles, no cycles, complete refinement paths, and deterministic output;
5. add neighboring-boundary compatibility checks and a full CPU camera-selection oracle over the generated hierarchy.

Only after this CPU hierarchy passes should the renderer/GPU path be extended.

## Workstation safety

All new work remained CPU-only. CMake/MSBuild builds were serialized with /m:1. Focused tests completed quickly. The full renderer suite and GPU stress were intentionally not started to protect the interactive workstation.
