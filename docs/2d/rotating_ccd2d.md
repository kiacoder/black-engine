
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

The original static-only sweeps deliberately do not replace the discrete solver for
existing contacts and do not resolve continuous dynamic-vs-dynamic
interactions. Substep remainder is not re-simulated after an impact.
This does not guarantee simultaneous-contact restitution, arbitrarily
slow/thin/near-grazing contact discovery, or throughput in large scenes.
Start overlapping objects still follow the ordinary contact path. The
continuous check is off by default. Keep [rotating contacts](rigid_contacts2d.md)
and [research notes](../../research/physics-rigid-body-roadmap-2026-12-17.md) handy.

## Moving crates: experimental room 7

Press **7** then **Enter**, or launch with --moving-ccd. The two panels start
with the same equal-mass boxes, heading toward each other at 150 units/s.
At 60 Hz the discrete path jumps from centers −1.5/+1.5 to +1/−1 without
contact. The continuous path detects contact at 6.66659 ms (analytic surface
closure: 6.66667 ms), stops near −0.5/+0.5 and reverses velocities. **R** resets.

Set Config::moving_ccd=true to opt in. Each substep predicts endpoints from a
single snapshot. The relative swept bounds reject remote pairs; each surviving
unordered pair is swept once, and the earliest impact or iteration-limit bound
advances all dynamic bodies to the same fraction. This avoids assembling
contacts from boxes at different times. With static_ccd also enabled, static
hits compete for that same earliest stop. Without moving_ccd, the original
static-only and discrete paths are unchanged.

This is a **CPU reference experiment**, not an event scheduler or GPU solver.
The shared stop clips even unrelated bodies and does not replay the remainder.
Gravity uses the existing full-substep velocity update. Initial contacts are
still handled discretely. Telemetry counts selected stops, not every simultaneous
contact, and fractions are measured on the configured substep timeline. The
next solver milestone is bounded remaining-time advancement and contact-island
handling. Keep this mode off by default.

Regression cases include the analytic head-on swap at 1/2/4 substeps with both
insertion orders, a lateral near miss, safe iteration exhaustion, spin against
a dynamic neighbor, and an earlier static hit in another lane. The separately
promoted BC-002 accepted timing fixture still checks 12 static cases.

Verified on THINKCOCO: Windows CTest 23/23, Ubuntu GCC ASan+UBSan passed
25 cases across moving CCD, full-tick timing, rotating contacts and static
CCD. Both canonical CLI output hashes match the previous build. The native
Win32 Workbench smoke exercises room 7 and all previously covered rooms.

## Finish the tick: experimental room 8

Press **8**, then **Enter**, or launch with --full-tick. Both panels detect
the same head-on hit at 6.66659 ms of a 16.67 ms tick. Room 8 compares the
H-018 stop at approximately −0.5/+0.5 with H-019's completed rebound at
approximately −2/+2. The original room 7 remains available.

Set Config::moving_ccd=true and Config::continuation_budget=1..8 to resolve
up to that many impacts per substep, then sweep the remaining time. Zero
preserves the H-018 first-hit behavior. A free tail still advances when all
permitted events were consumed. If another impact is found after the cap,
the world retains the most recently solved pose. A sweep iteration limit
instead advances to its certified safe fraction without solving an
uncertified impact. Step reports these separately as ccd_event_limited and
ccd_limited; ccd_unspent_fraction measures the time not simulated, over the
whole tick. The time-of-impact clock is still the nominal substep timeline.

The reference path applies its gravity kick once per substep. It sweeps and
solves on the same global clock and does not apply cached impulses twice
inside that substep. This is still a small-scene, opt-in CPU experiment:
start-contact rotation, robust simultaneous impacts, spatial partitioning,
contact islands, and hardware parity are not claimed. A three-wall-hit
ricochet, head-on motion at 1/2/4 substeps, gravity, and both work caps are
covered by ccd_continuation_tests.cpp.

Verified on THINKCOCO: Windows CTest 24/24, Ubuntu GCC ASan+UBSan 28
cases/scenario groups across five suites, and both canonical CLI golden hashes
unchanged. Native Workbench room 8 input and paint smoke passed.
