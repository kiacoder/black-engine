# Physics experiments: from a two-crate test to a dense pile

**Worked example.** A physics engine needs correct, bounded behavior under the scenes the game actually uses. The [rigid-body research roadmap](../research/physics-rigid-body-roadmap-2026-12-17.md) links the literature and experiment records. These fixtures are local CPU evidence, not a general solver ranking or GPU physics support.

## Choose a lane before testing

- [Translation-only arcade 2D](../docs/2d/physics2d.md): fixed step, axis-aligned bodies, bounded budgets. Ghost Circuit stays on its replay-compatible kinematic path.
- [Rotating 2D CCD](../docs/2d/rotating_ccd2d.md): box rotation and contact experiments. Keep experimental options off unless a test or game explicitly opts in.
- [3D Crate Lab](../docs/3d/crate_lab.md): matched Jolt/Bullet inputs for impact, ramp and piles. The [walkthrough](../docs/3d/crate_walkthrough.md) is a separate Jolt first-person reference, not a replacement for the paired fixture.

## Build a ladder of tests

1. **Check the invariant.** A centered impulse should add no angular speed in the crate fixture; the same off-center impulse should spin it. Then test a ramp and supported stack.
2. **Test a costly but ordinary case.** Sparse pair selection should preserve the full sweep and result order before you compare cost. H-024 went from 22,800 to 17 planner visits with the same 14 full sweeps; median whole-tick time went from 98.2 to 55.1 microseconds.
3. **Test the holdout.** In the 88-body sustained pile, the same optimization cut visits about eightfold yet got slightly slower and both paths left 99 of 180 ticks unfinished. Count sweep and event caps, fallback, unspent drift, p99 and missed impacts before promoting the default. Do not optimize the proxy counter instead of the game outcome.
4. **Reduce a failure to one contact.** Capture pair input and time at the earliest disagreement. Check candidate selection, sweep hit, manifold generation and impulse separately. A sweep can correctly find a hit while the clipped manifold is empty. Test exact-touch, tiny gaps, already-overlapping and separating starts separately. H-032 verified release and re-entry for 24 orientations, not all overlapping or simultaneous-contact cases.
5. **Keep the reference playable.** Compare forward and reversed insertion order and a finer-step reference on symmetric and offset crashes. Replay the canonical input before/after before taking a default change. Show the real slow-motion scene if it exposes a one-tick difference.

## Read the 3D result in context

In the crooked-pile support-removal comparison, Jolt reached the shared quiet threshold at tick 80 and Bullet at 115. Bullet's p99 backend tick was 30.7 microseconds versus Jolt's 41.3 microseconds. Both ended with the same top crate height. Settling, tail cost and reported sleep are different metrics. The experiment justified trying Jolt in the walkable room; it did not establish the best solver across large scenes, platforms or hardware.

Before expanding that recommendation, use matched authored parameters and the same actions, then add character motion, dynamic contacts and a representative level workload. Retain the raw numbers and full limits in the [lab protocol](../docs/3d/crate_lab.md).
