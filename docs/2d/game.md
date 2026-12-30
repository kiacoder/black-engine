# Kinematic reference game

B-037 through B-042 add a static collider list, earliest filtered swept AABB query, bounded slide response, merged prepared draw sources, and a headless fixed-step game with walls and a collectable goal. Collision ties preserve insertion order; initial overlaps halt without depenetration. Floating-point contact rounding may stop motion conservatively. The world scans all static colliders; no dynamics, acceleration, rotated shape collision, broadphase or solver.

Merged draws are validated and stable sorted by layer/order, with caller source order breaking equal-key ties. Batches are rebuilt with material/clip/capacity state. The reference game consumes mapped button snapshots; scripted inputs move around a wall, collect a goal, freeze movement, and render CPU pixels. It is not a native interactive application. Scene store lifetime is bound to the game; game copying is disabled.

The standalone game suite verifies contacts, filtering, overlap behavior, merged painter order and the full scripted simulation. No RHI, root CMake or platform changes.

[Implementation](../../engine/2d/reference_game2d.h) · [Regression tests](../../tests/2d/game_tests.cpp) · [All 2D examples](../../wiki/2D-and-Vector-Rendering.md#engine-examples)
