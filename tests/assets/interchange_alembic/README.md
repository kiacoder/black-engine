# Alembic geometry cache acceptance profile (batch 2026-12-22)
Native upstream C++ SDK reader; binary Ogawa only. No Blender executable needed to import. Offline pinned dependency is optional (see engine/alembic_vendor).

Supported in this lane:
- Archive traversal through transform/plain group hierarchy; stable full-path mesh identities.
- Polygon meshes, including changing face topology and point animation across authored samples. At an exact authored event select floor sample per property; no interpolation between samples.
- Simple convex and concave planar polygons (3-128 corners); deterministic triangulation, strict malformed/self-intersecting rejection and corner-stream fidelity.
- Full transform composition, inherit flag, mirrored winding, normal inverse-transpose, explicit source up/unit, UV V conversion; indexed and unindexed UV/normal constant, uniform, vertex/varying and facevarying scope. Missing normals become flat per-face normals.
- Max file 128 MiB; 8192 objects, 4096 meshes, depth 128, 4096 distinct time events, 2M schedule checks, 2M output vertices, 6M triangle indices and bounded polygon work per sample. SDK allocations occur before some checks; this is NOT a sandbox for untrusted files.

Explicitly outside this profile: HDF5, SubD, curves, cameras, points-only and volumes, instances, overlapping face sets and authored material schemas, hidden/animated visibility, arbitrary geometry parameters (including Pref/ORCOs), collinear/nonplanar polygons without upstream triangulation, velocity/motion-vector propagation and arbitrary user metadata persistence. No schema parity or GPU-specific cache interpolation claim. Hierarchy is flattened to world coordinates for geometry cache; material bridge is intentionally not claimed. Source units/up are explicit options; defaults RH Y-up metre, clockwise authored polygon faces.

## Independent fixture
`blender_animated_quad.abc` generated from adjacent `generate_blender_fixture.py` in Blender 5.2.2 LTS (d13f752e3b9c), using native Alembic exporter with original generated geometry and no third-party art. Command:
```
blender --background --factory-startup --disable-autoexec --python generate_blender_fixture.py -- blender_animated_quad.abc
```
Three frames at 24 FPS (absolute times 1/24, 2/24, 3/24), X translation 1, 2, 3 and local Blender Z shape-key raise 0, 0.5, 1. Engine expected x bounds [1,2], [2,3], [3,4], z bounds [-1,0], flat Y heights 0,0.5,1. Source is a single UV-mapped quad; expected four corners, six triangle indices. ORCOs and custom properties disabled because the bounded profile rejects arbitrary geometry channels. Blender writes optional archive .childBnds metadata; engine accepts typed root bounds and computes from actual positions.

Test `tests/alembic_import_tests.cpp` uses independent upstream SDK writer for binary Ogawa fixtures (including changing topology quad to triangle), mismatched transform and geometry time schedules, exact floor selection, coordinate conversion and corrupt/hidden/malformed polygon refusal; also checks the independent Blender fixture if passed as first argument. Windows MSVC 19.52 /W4 /WX Release DLL CRT, native SDK immutable source versions and independent Blender fixture passed locally. Other platform/CI qualification tracked separately.


# Batch 2 qualification: simple concave polygons and face-set partitions

The native Ogawa reader now accepts simple convex **and concave** planar faces with 3-128 corners. It projects onto a dominant-axis plane, checks edges for crossings/contact, retains existing fan ordering for convex faces, and applies deterministic ear clipping for concave faces. Each predicate is charged to the per-sample polygon work budget, all output triangles have the expected winding and area conservation, and each original corner retains its UV and normal association. Self-intersections, collinear/duplicate corners, nonplanar polygons and work-bound overflow still fail transactionally.

Native face-set membership is partitioned into draw-ready geometry parts. The original shape full path identifies unassigned faces; each set uses its authored child full path. Sets are sorted for stable order, empty partitions emit no draw part, and animated membership introduces its own authored time events and floor samples. Each face has exactly one owner; duplicate memberships, intersecting face sets, invalid face indices, unsupported arbitrary face-set attributes and actual authored material schemas are rejected. Face-set names preserve material-slot/group identity, not shader or material appearance.

## Original Blender partition fixture

`generate_blender_partition_fixture.py` creates a six-corner L-shaped planar face (area 3) and detached quad (area 1) with separate Stone and Metal material-slot names, explicit UV coordinates, independently animated shape keys and object transforms; exports **untriangulated** native Alembic with face sets using Blender 5.2.2 LTS (d13f752e3b9c).
```
blender --background --factory-startup --disable-autoexec --python generate_blender_partition_fixture.py -- blender_concave_facesets.abc
```
The 4463-byte fixture is generated entirely from original procedural geometry. Numeric checks for all three frames prove:
- two named parts /Stone and /Metal with exactly 6+4 corner vertices, 4+2 triangles;
- areas 3+1 and positive engine Y-axis winding;
- Y-up deformations 0, 0.5, 1 and correct per-corner normal and indexed UV;
- previous quad fixture remains correct.

Upstream SDK-written binary fixtures exercise a changing membership schedule separate from geometry, unassigned faces, local partition indices and generated normals, overlapping/duplicate/out-of-range face assignments and malformed polygons. A failed sample retains the previously published parts. Windows MSVC 19.52 /W4 /WX Release DLL CRT and WSL GCC C++23 -O2 -Wall -Wextra -Wpedantic -Werror both passed this suite and both original Blender fixtures. Run executable with both fixture paths to include independent exporter comparisons.

Limitations remain: HDF5, SubD, curves, cameras, points-only and volumes, instances, authored materials/shaders, hidden/animated visibility, arbitrary imported vertex channels, velocity/motion-vector propagation and arbitrary user metadata persistence; nonplanar/collinear polygons should be triangulated upstream. The third-party parser still executes in-process. This is a more capable bounded geometry-cache lane, not a full Alembic specification conformance claim.
CLI proof: fresh CPU CMake builds with BLACK_ENGINE_ENABLE_ALEMBIC=ON and pinned static SDK on both Windows and WSL ran black_geometry_cache alembic-cook, inspect and play. The source ABC SHA256 is 602066538d8bd7e642369111f23cf93da2fedbf12208c42ea683c2c21dc99220; both generated 2168-byte .bgcache files have identical SHA256 8a90966d2567d1c47fd7ba851a8b0425e9a822c415135ec73d1738638df51c37. Each of the 3 authored samples has 2 parts, 10 vertices, 6 triangles. Exact position hashes are 10048377960646653141, 16062948137995143157 and 18022003311419127541. SELF_CONTAINED_GEOMETRY_CACHE_PLAYBACK PASS on both platforms (CPU; no graphics parity claim).
## Sequential native archive performance gate

`ForEachAlembicSample` opens one scoped native archive, scans the complete authored sample schedule once, then decodes and passes one validated sample at a time to a synchronous visitor. Existing random-access inspect/sample APIs are retained. The geometry hierarchy and payload still need per-frame traversal; the visitor span expires when the callback returns. The geometry cache builder stages encoded frames under its own 256 MiB budget and publishes only after all callbacks succeed. This is not an out-of-core streaming .bgcache runtime, nor a sandbox for the SDK parser.

Aggregate clip limits supplement per-sample limits: 16 million decoded vertices, 48 million triangle indices, 128 million polygon predicates, 16 million object visits, alongside 4096 unique authored sample events. Telemetry counts successful archive open, schedule scan, validated and delivered samples, aggregate decoded work and peak output sample vertices/indices. Consumer rejection stops immediately and propagates the supplied reason.

The real SDK-written analytic long-clip regression authors 240 frames at 30 Hz, starting at second 5, with a triangle moving +0.01 m per sample. Previous reopen/rescan and sequential path match exact positions and topology. Single local measurements (not a general performance guarantee; no timing threshold in tests):
- Windows MSVC strict native test: 85.4715 ms legacy -> 16.0424 ms sequential (~5.3x).
- WSL GCC optimized strict native test: 15.9128 ms -> 4.51741 ms (~3.5x).
- Both: 1 archive open versus prior inspect plus one open per sample (241), 1 schedule scan, 480 object visits, peak 3 decoded vertices and 3 indices. Visitor stops after 3 accepted deliveries; the 4097-sample fixture is refused before any callback.
- Actual Windows and WSL black_geometry_cache alembic-cook / play both passed for the original Blender partition fixture, reporting one open/scan, 3 delivered samples, peak 10 vertices/18 indices. Sequential cooked bytes remained identical to prior cook on both OS: SHA256 8a90966d2567d1c47fd7ba851a8b0425e9a822c415135ec73d1738638df51c37. CPU playback only.
