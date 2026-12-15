# Projected LOD error and hysteresis

[Implementation](../engine/black_mesh_lod_selection.cpp) · [Numeric and policy tests](../tests/black_mesh_lod_selection_tests.cpp) · [Hierarchy tests](../tests/black_mesh_lod_hierarchy_tests.cpp) · [Seam tests](../tests/black_mesh_lod_transition_tests.cpp).

## Work a real fixture through the equation

Define e as world-space error, H as viewport height in pixels, θ as vertical field of view, d as distance to the bound's center, r as radius, and n as the positive near-plane distance. The implementation uses:

**error_px = e × H / (2 tan(θ/2) × max(d − r, n))**

The reference case uses e=0.1, H=1080, θ=60°, d=10, r=1, n=0.1. With an effective denominator distance of 9, the result is about **10.3923 px**. Doubling the pixel height doubles the estimate. Widening the FOV lowers it. The near-plane clamp protects the scalar estimate from a zero denominator, not from projection distortion or a poorly chosen bound.

## Write the state machine before tuning the thresholds

The parent refines only above the refine threshold; children coarsen only below the coarsen threshold. At a threshold boundary or between the two, the current representation stays. If refine is ≤ coarsen, the code rejects the pair. For thresholds 8 and 5, a parent facing the sequence 4 → 9 → 7 → 5 → 4 would select parent → children → children → children → parent. A stateless threshold at 8 would select parent at 7 again.

Error estimation, state transitions and seams need their own tests. The operational path must supply world-space error after scale conversion, enforce ancestry/neighbor constraints, and check boundaries when levels differ. A single projected number does not prove that the rendered frontier is valid.

**Experiment:** Sweep a camera back and forth across a level boundary. Report the selection count and seam failures independently. Repeat with a different viewport height while preserving FOV. Compare against the [full Black-Mesh research trace](Black-Mesh-Research-Trace.md).
