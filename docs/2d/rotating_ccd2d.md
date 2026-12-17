
# Continuous detection for rotating 2D boxes

This is an opt-in experimental path in the rotating rectangle world.
The old [axis-aligned sweeps](physics2d.md) and Ghost Circuit replays are unchanged.

## Try it in Physics Workbench

Press **6**, then **Enter** to run exactly one 60 Hz tick. The two panels
differ only in whether continuous detection is enabled. Press **T** to
switch from fast toss to spin-in-place and **R** to restore the initial
pose. You can also launch directly with --ccd.

- **Fast toss:** the old end-of-tick body is beyond a thin vertical wall.
  The continuous path stops at the near face and the manifold solver changes
  the incoming velocity.
- **Spin-in-place:** the rectangle starts with zero center velocity and both
  endpoint poses clear the horizontal wall. Its corner strikes in between;
  the continuous path cuts the angular travel and applies contact response.

## Query and world integration

rotating_ccd2d.h provides sweep_rotating_boxes for two rectangles, linearly
moving centers and constant angular displacement. A fixed SAT witness
axis and a maximum projected closing speed certify each safe advance.
The bound uses the body's outer radius times its angular travel, so it
accounts for pure rotation. It reports a near-contact fraction, not an
exact zero-gap root. Initial contact is distinct from later impact.
A query exhausted at its iteration budget returns its last certified
advance, not a miss.

In rigid_world2d.h, set Config::static_ccd=true to sweep fast dynamic
boxes against statics. Translation plus angular surface travel triggers
the sweep; a conservative swept radius bounds the static candidates.
World integration clips at the earliest impact or safe exhausted fraction,
discards the rest of that substep, then uses the existing manifolds for
impulse and friction. Query work is bounded by the configured iteration
budget and the built-in body cap. Step telemetry includes CCD hits,
limits, and the first impact fraction of the full tick.

## Tested scope and limitations

Tests cover analytic linear and pure angular contact time, pair ordering,
relative motion, parallel clearance, two endpoint misses, finite-value
guards and conservative budget exhaustion. A dense time-sampling check of
160 seeded crossing paths checks that a hit or safe bound is not later
than the first sampled overlap. Sampling is a regression oracle, not a
proof of accuracy for all geometry.

World-level sweeps deliberately do not replace the discrete solver for
existing contacts and do not resolve continuous dynamic-vs-dynamic
interactions. Substep remainder is not re-simulated after an impact.
This does not guarantee simultaneous-contact restitution, arbitrarily
slow/thin/near-grazing contact discovery, or throughput in large scenes.
Start overlapping objects still follow the ordinary contact path. The
continuous check is off by default. Keep [rotating contacts](rigid_contacts2d.md)
and [research notes](../../research/physics-rigid-body-roadmap-2026-12-17.md) handy.
