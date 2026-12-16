# Black Engine 2D sprite preparation

B-007 through B-012 extend the CPU foundation without a graphics backend.

- Geometry expansion: each prepared batch gets contiguous vertices and local unsigned 16-bit indices; a 16,384-quad batch uses indices 0 through 65,535. Batch ranges, material and clip consistency and finite vertex data are checked.
- Clipping: screen-space half-open integer rectangles; nested intersection supported, empty submissions discarded. Clip changes split adjacent batches without disrupting painter ordering. A future renderer must apply the scissor and clamp it to framebuffer bounds.
- Atlas regions: positive pixel subrectangles within a texture, optional half-texel inset. The helper replaces UV endpoints; it does not allocate textures or generate mip padding.
- Animation: positive finite frame durations, cumulative timeline, binary-search sampling, loop and once modes. Frames carry atlas coordinates; atlas dimensions are checked when applying a frame. Callers supply elapsed seconds.
- Visibility: conservative projected vertex bounds against viewport and optional scissor; rotated sprites/cameras are supported. Edge-touching geometry can be retained; false positives are intentional.

The standalone test project now includes foundation and pipeline suites. This is still CPU draw preparation: no GPU submission, texture ownership, automatic atlas packing or automatic culling of the render queue. No root build integration yet.
