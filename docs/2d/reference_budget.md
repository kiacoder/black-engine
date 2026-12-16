# CPU reference-render budgets

`render_reference_2d(image, prepared, textures, budget)` limits draw and batch
counts to 65,536 each and candidate pixel tests to 67,108,864 per call by default.
Callers may choose different limits with `ReferenceRenderBudget2D`.

The pixel limit counts each triangle's screen- and clip-clamped bounding box,
not just its covered pixels, so it accounts for overdraw and bounds actual
raster-loop iterations. Offscreen and degenerate triangles cost zero pixel
tests. Draw and batch limits still apply. The limit covers one reference-render
call, not queue construction or direct calls to `raster_triangle_2d`.

If either limit is exceeded, the renderer throws `std::length_error` before
writing any pixels. Malformed commands also fail preflight. Preflight inspects
existing batches instead of allocating expanded vertex and index streams.

The `black_2d_budget` CTest exercises exact and exceeded limits, atomicity across
batches, clipping, offscreen and degenerate draws, and malformed input. The
portable export script additionally checks demo and replay frame hashes.
