# 2D collision and tile world primitives

B-031 through B-036: finite AABBs and conservative affine bounds, strict positive-area overlap, mutually enabled collision category/mask filtering, and translation-only swept AABB against stationary bounds. Sweeps report normalized first contact and a face normal; initial overlap is flagged without depenetration. Edge-only tangency is not a collision; a tied entry uses X first. No rigid-body solver, rotation sweep or broadphase.

TileMap2D uses a bounded dense row-major grid, nonzero definition IDs, explicit solid flags and per-definition sprite/material. Collection projects and culls tiles, preserving row-major tie order. Cell coordinates define placement centers, not automatic sprite resizing. The grid scan is linear, and output is a separate prepared draw list; combining tile and scene painter ordering is future work. No chunk streaming, collision solver binding or editor.

The standalone world test suite covers bounds, filtering, sweep edge cases, tile validation and pixel output through the CPU reference renderer.

## 2D physics follow-up (2026-12-17)

The primitive/tile APIs above stay unchanged. For opt-in dynamics see [rotating contacts](rigid_contacts2d.md) and [axis-aligned physics](physics2d.md).
