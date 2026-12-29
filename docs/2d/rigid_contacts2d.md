
# Rotating 2D contacts

An opt-in rigid body path for small scenes. Ghost Circuit replay and the legacy
[axis-aligned physics](physics2d.md) are intentionally unchanged.

## Try it

In the Windows Physics Workbench press **5** for the rotating room. A tilted
crate lands alongside a crooked pile. **Enter** kicks the top crate; **D**
removes the floor; **M** toggles the yellow contact points; **Space** pauses;
**N** steps while paused; **R** resets. You can launch directly with
--rigid. The included black_2d_impact_lab is the earlier equal-impulse,
center-versus-corner comparison, now built from this checkout.

## Modules

- angular2d.h: poses, rectangle inertia, point velocities, point impulses, and
  a frictionless one-point impact helper.
- box_manifold2d.h: rectangular SAT and incident-edge clipping; one or two points
  ordered deterministically with feature IDs. Unchanged features can retain
  impulses while anchors remain nearby and normals agree.
- rigid_world2d.h: fixed 60 Hz simulation, 1/2/4 selectable substeps,
  warm-started sequential impulses, separate position correction, and friction
  limited by current normal impulse. Static or dynamic rectangular bodies.
- rigid_fixture.h: actual corner landing and crooked pile with no authored
  pose changes. The same fixture is used by native Workbench and headless tests.

Include rigid_world2d.h and link Black::Physics2D. Create a world, add Box
and optional Material values, then call tick once per fixed update and read
poses by ID. Contacts are a borrowed view; copy before mutation/advancing.
Coordinates are in consistent world units and angles are in radians; y-down
screen adapters show positive angles turning clockwise. The experimental
default is 4 substeps, 8 velocity iterations and 4 position iterations per
substep. The solver rejects an out-of-range step without publishing partially
updated bodies. World operations are single-threaded; stable API/ABI and
cross-compiler bitwise determinism are not assumed.

### Body creation and default capacity (2026-12-29)

The default world accepts 96 bodies, the current supported upper bound.
Smaller authored capacities still work and preallocate their own bounded solver
storage; the higher default reserves more pair/contact storage. Use
`world.create_checked(box, material)` for a result containing an optional ID
and `CreateError`. A caller can distinguish capacity exhaustion, ID exhaustion,
invalid box data, motion on a static body, invalid friction and invalid
restitution with `create_error_message(result.error)`. Failed creation does
not consume an ID or alter existing bodies or published contacts. The legacy
`create` API still returns an optional ID. `size()` and `capacity()` make
admission limits observable. This is not unbounded world support.

The default broad phase uses the adaptive sorted contact gather when there are
more than eight bodies. The original all-pairs reference is selectable with
`Config::sorted_contact_gather = false`. Contact solver ordering and the
separate experimental moving-CCD policy are unchanged.

## Verify

The independent Angular and rotating-world suites cover analytic mass/inertia
and momentum, 500 seeded elastic impacts, 2,000 geometry pairs, tipping and
resting, friction, a crooked stack, kick and removed-floor response, same-build
determinism, capacity and failed-step publication. The original AABB thin-wall
and Ghost Circuit suites still run separately. Use black_2d_rigid_tests
--profile for 1/2/4 substep comparison in the same four-crate fixture.

## Limitations

The default rotating path is discrete and can tunnel. An opt-in
[continuous rotating-box sweep and Workbench comparison](rotating_ccd2d.md)
now cover fast moving boxes against static geometry. No joints,
arbitrary convex shapes, sleeping islands or rollback serialization yet.
Contact count in the HUD is the last substep; reused impulse count covers
the last tick. Position correction permits a small overlap tolerance. No
production throughput claim from a four-body microbenchmark.

Read the [source-backed research and roadmap](../../research/physics-rigid-body-roadmap-2026-12-17.md).

## First local measurement (THINKCOCO, Windows x64 Release)

Four dynamic crates and one static floor, 1,800 timed ticks per configuration,
scene recreated every 600 ticks, no drawing. Same configured total per tick:
16 velocity passes and eight position passes, distributed across substeps.
Timers exclude fixture resets and measurement of the resulting pose.

| Substeps | Median | p99 | Maximum sampled floor penetration |
|---:|---:|---:|---:|
| 1 | 6.1 us | 9.4 us | 0.00655 units |
| 2 | 8.3 us | 15.7 us | 0.00395 units |
| 4 | 7.9 us | 9.2 us | 0.00685 units |

In this run two substeps reduced the sampled penetration but had the highest
p99. This small, single-run result does not rank the solvers or establish a
hardware budget; detection costs and timing noise differ. Do not select the
release default from these numbers alone. The interactive default uses a
different, higher per-tick iteration budget.
