# Draw validation and tile lifetime

B-073–078 extend resource lifetime safety to dense tile maps. Moved-from maps are explicitly empty and reject collection/definition/access until reassigned. Copy assignment stages a replacement before publishing it. Valid material blend/filter enums are enforced at submission, sprite and tile registration, geometry expansion, merging and CPU rendering. Invalid direct triangle inputs (including UVs, filter and moved-from textures) are rejected before writes, even for degenerate geometry. Finite UVs outside the unit interval remain supported via clamp-to-edge.

The checks do not impose a total frame sprite budget or a triangle coordinate conditioning guarantee. Prepared draw lists are mutable public values and callers must not mutate them concurrently with rendering. The portable validation suite tests failure paths and unchanged target pixels.

Ahura H-005 (02ee7bf) is incorporated: sprite stores reject binding directly to temporary scenes at compile time. Named scenes must still outlive their bound stores.

[Implementation](../../engine/2d/render_queue2d.h) · [Regression tests](../../tests/2d/validation_tests.cpp) · [All 2D examples](../../wiki/2D-and-Vector-Rendering.md#engine-examples)
