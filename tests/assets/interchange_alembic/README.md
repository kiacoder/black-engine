# Alembic geometry cache acceptance profile (batch 2026-12-22)
Native upstream C++ SDK reader; binary Ogawa only. No Blender executable needed to import. Offline pinned dependency is optional (see engine/alembic_vendor).

Supported in this lane:
- Archive traversal through transform/plain group hierarchy; stable full-path mesh identities.
- Polygon meshes, including changing face topology and point animation across authored samples. At an exact authored event select floor sample per property; no interpolation between samples.
- Convex planar polygons (3–128 corners), strict preflight for malformed/concave/self-intersecting polygons, triangle fan only after convexity validation.
- Full transform composition, inherit flag, mirrored winding, normal inverse-transpose, explicit source up/unit, UV V conversion; indexed and unindexed UV/normal constant, uniform, vertex/varying and facevarying scope. Missing normals become flat per-face normals.
- Max file 128 MiB; 8192 objects, 4096 meshes, depth 128, 4096 distinct time events, 2M schedule checks, 2M output vertices, 6M triangle indices and bounded polygon work per sample. SDK allocations occur before some checks; this is NOT a sandbox for untrusted files.

Explicitly outside this profile: HDF5, SubD, curves, cameras, points-only and volumes, instances, authored face sets/materials, hidden/animated visibility, arbitrary geometry parameters (including Pref/ORCOs), concave or nonplanar polygons without upstream triangulation, velocity/motion-vector propagation and arbitrary user metadata persistence. No schema parity or GPU-specific cache interpolation claim. Hierarchy is flattened to world coordinates for geometry cache; material bridge is intentionally not claimed. Source units/up are explicit options; defaults RH Y-up metre, clockwise authored polygon faces.

## Independent fixture
`blender_animated_quad.abc` generated from adjacent `generate_blender_fixture.py` in Blender 5.2.2 LTS (d13f752e3b9c), using native Alembic exporter with original generated geometry and no third-party art. Command:
```
blender --background --factory-startup --disable-autoexec --python generate_blender_fixture.py -- blender_animated_quad.abc
```
Three frames at 24 FPS (absolute times 1/24, 2/24, 3/24), X translation 1, 2, 3 and local Blender Z shape-key raise 0, 0.5, 1. Engine expected x bounds [1,2], [2,3], [3,4], z bounds [-1,0], flat Y heights 0,0.5,1. Source is a single UV-mapped quad; expected four corners, six triangle indices. ORCOs and custom properties disabled because the bounded profile rejects arbitrary geometry channels. Blender writes optional archive .childBnds metadata; engine accepts typed root bounds and computes from actual positions.

Test `tests/alembic_import_tests.cpp` uses independent upstream SDK writer for binary Ogawa fixtures (including changing topology quad to triangle), mismatched transform and geometry time schedules, exact floor selection, coordinate conversion and corrupt/hidden/concave refusal; also checks the independent Blender fixture if passed as first argument. Windows MSVC 19.52 /W4 /WX Release DLL CRT, native SDK immutable source versions and independent Blender fixture passed locally. Other platform/CI qualification tracked separately.
