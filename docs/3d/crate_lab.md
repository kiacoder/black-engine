# Black Engine 3D Crate Lab (H-033)

An isolated Windows prototype and headless 3D baseline. Jolt 5.3.0 is a **reference backend**, not a decision to replace the 2D solver or a production integration. The front end consumes renderer-neutral box poses, never a Jolt type. Jolt steps on one CPU thread at 60 Hz (two collision steps per tick); the Win32 viewer uses CPU geometry and GDI. A GPU viewer is not included. H-034 adds an optional Bullet 3.25 lane, without changing the engine-wide default.

For the rationale behind keeping this comparison separate from the arcade and walkable paths, see [Physics experiments](../../wiki/Physics-Experiments.md).

## Play

- **1:** impact room. Compare **C** (center shove) against **V** (off-center shove) with **R** between trials.
- **2:** release a crate above a ramp and watch it settle on the floor.
- **3:** watch a five-crate stack settle, then knock its top crate.
- **4 / X:** load the crooked stack, allow it to settle, then withdraw its bottom support. Both solvers receive the removal on the same tick; no lateral pull impulse is simulated.
- **Tab:** comparison, Jolt-only, or Bullet-only view (when Bullet is built). Both lanes continue stepping.
- **Space / N:** pause and advance exactly one tick while paused.
- **Left / Right:** orbit the room. **Esc** closes it.

## Build and verify

Use a local unmodified checkout of [Jolt v5.3.0](https://github.com/jrouwe/JoltPhysics/releases/tag/v5.3.0), commit `0373ec0dd762e4bc2f6acdb08371ee84fa23c6db`. This lab's standalone CMake does not fetch dependencies and does not change the main Black Engine or 2D build.

```powershell
cmake -S tests/3d -B build-crate -DBLACK_JOLT_SOURCE=D:/path/to/JoltPhysics -DBLACK_BULLET_SOURCE=D:/path/to/bullet3
cmake --build build-crate --config Release --parallel 1
ctest --test-dir build-crate -C Release --output-on-failure
.\build-crate\Release\black_crate_lab_check.exe trajectory.csv metrics.csv
.\build-crate\Release\black_crate_lab.exe
```

The check runs real impulses, a ramp fall, a resting stack, and a supported pile drop. Times are not a dense-scene, GPU, or cross-platform determinism claim. The viewer is a simple orthographic debug view with sorted faces, not a general depth-buffered 3D renderer. Room resets reconstruct the physics world; they do not touch the mature 2D path or replay files. Bullet may be omitted for a Jolt-only build. To enable the paired view, use clean [Bullet 3.25](https://github.com/bulletphysics/bullet3/releases/tag/3.25) commit `2c204c49e56ed15ec5fcfa71d199ab6d6570b3f5`.

## H-033 first measured baseline (historical; original restitution)

THINKCOCO, Windows Release, single CPU thread. The same 4,000 N·s shove
gave 0.000 rad/s at the center versus 14.095 rad/s off-center before
floor contacts. The ramp crate ended at x=4.188 m and y=0.500 m. All
five stack bodies were asleep after the 600-tick test. One 900-sample
headless stack run measured 22.8 µs median and 43.3 µs p99. These
are reference observations, not regression thresholds.

## H-034 comparison protocol

- One scene authoring path supplies positions, orientation, dimensions, and actions.
  Dynamic crate density is 1,000 kg/m³; matched impulse response is checked at 4 m/s.
  Gravity is 9.81 m/s². Both use a 60 Hz app tick with two half-steps, 0.04 m
  box rounding/margin, zero restitution, and the same nominal damping. Bullet multiplies its
  body frictions, so per-body input is the square root of the authored coefficient
  to match Jolt’s geometric mean. Contact geometry, damping laws, iterations,
  stabilization, and sleeping heuristics remain solver-specific.
- Let both crooked piles settle for 480 ticks, then remove one static support
  and wake all dynamic crates. Tick 1 in the trace is the first tick after removal.
  Fixed supports are removed, not animated. The trace records the top crate and
  the maximum linear/angular speed over all remaining dynamic crates.
- Quiet time is the first tick of the final quiet interval: at least 30
  consecutive samples below 0.04 m/s and 0.06 rad/s for every dynamic body.
  This is distinct from a backend's reported sleep state.
- Headless timing covers only each backend tick, not pose collection, drawing,
  or scene creation. Eight trials of 420 ticks per scenario per backend, with
  order reversed on alternating trials; median, p99 and max are reported. Host
  scheduling can inflate an individual max. This is a tiny demonstration, not
  a performance ranking for larger scenes.


### THINKCOCO result

Both solvers passed. The crooked pile became quiet at tick 80 (Jolt) vs
115 (Bullet); both ended with the top crate at 3.50 m. That fixture's
p99 was 41.3 µs vs 30.7 µs, while observed maxima were 106.1 µs vs
464.1 µs. The same corner shove started both at 14.09 rad/s, but final
x differed by about 0.42 m. Keep Jolt for the next walkable prototype
and retain Bullet as the reference comparison; tiny-room timing is not
a production backend selection gate.

The separate [walkable first-person room](crate_walkthrough.md) uses Jolt
without changing the original side-by-side comparison.
