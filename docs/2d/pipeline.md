# Black Engine 2D sprite preparation

B-007 through B-012 extend the CPU foundation without a graphics backend.

- Geometry expansion: each prepared batch gets contiguous vertices and local unsigned 16-bit indices; a 16,384-quad batch uses indices 0 through 65,535. Batch ranges, material and clip consistency and finite vertex data are checked.
- Clipping: screen-space half-open integer rectangles; nested intersection supported, empty submissions discarded. Clip changes split adjacent batches without disrupting painter ordering. The [CPU rasterizer](../../engine/2d/reference_raster2d.h) intersects the scissor with the target bounds. Any new backend must preserve that behavior.
- Atlas regions: positive pixel subrectangles within a texture, optional half-texel inset. The helper replaces UV endpoints; it does not allocate textures or generate mip padding.
- Animation: positive finite frame durations, cumulative timeline, binary-search sampling, loop and once modes. Frames carry atlas coordinates; atlas dimensions are checked when applying a frame. Callers supply elapsed seconds.
- Visibility: conservative projected vertex bounds against viewport and optional scissor; rotated sprites/cameras are supported. Edge-touching geometry can be retained; false positives are intentional.

The [standalone suites](foundation.md#run-the-standalone-tests) exercise CPU draw preparation. Callers manage texture lifetime, atlas placement and visibility decisions. See [CPU textures](textures.md) for sampling and the [backend contract](dual_backend.md) for submission.

[Geometry](../../engine/2d/geometry2d.h) · [Atlas](../../engine/2d/atlas2d.h) · [Animation](../../engine/2d/animation2d.h) · [Visibility](../../engine/2d/visibility2d.h) · [Regression tests](../../tests/2d/pipeline_tests.cpp) · [All 2D examples](../../wiki/2D-and-Vector-Rendering.md#engine-examples)
