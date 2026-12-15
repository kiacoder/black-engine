# Project Horizon playable polish - 2026-12-11

## Scope
Demo-local source changes, preserving v63 scene assets, shared renderer options, BVG thresholds and existing uncommitted experiments.

- Orbit camera boom: conservative inflated obstacle AABBs (including tree proxies), sampled ground along the boom, bisection at first blocked sample; clear distance 4.35 m, clearance 0.22 m.
- Correct analytic radial derivative for procedural limb normals; duplicate cap rims with axial normals and planar UVs.
- Reset clears moving and jump latch.
- Grounding test extended with clear/blocked camera, reverse direction, tree proxy, vertical terrain clearance and limb normal/stream checks.

## Limitations
Obstacle proxies are incomplete, not triangle-accurate; already-overlapping pivot can exit a proxy, and the 0.12 m minimum boom can still clip near an obstruction. No camera smoothing or full mesh raycast yet. No scene lighting changes or claim of improved measured rendering performance.

## Qualification
Release rebuild started through BlackBridge using the CMake executable recorded in the existing cache. Existing cache uses C: junction to D: repository. Native capture and CPU regression result not yet recorded at authoring time. Do not treat source implementation as visual acceptance.
