
# Black Engine 2D Physics

Black::Physics2D is a dependency-free C++23 CPU module for small,
translation-only arcade scenes. It does not own the game loop, scene graph,
renderer, input, or assets. Link Black::Physics2D and include "physics2d.h".
An external CMake project can include cmake/BlackPhysics2D.cmake from the
checkout without configuring Black Engine's graphics build.

For lane selection and the tests used to assess rotating CCD and 3D separately, see [Physics experiments](../../wiki/Physics-Experiments.md).

## Minimal integration

    namespace sim = black::two_d::physics;
    sim::World world;
    const auto floor = world.create({{0, 5}, {20, 1}});
    const auto actor = world.create({{0, 0}, {.5, .5}, {}, 1});
    if (!floor || !actor) return;
    if (world.tick().status != sim::Status::advanced) return;
    const auto position = world.read(*actor)->center;

Use one tick per fixed interval (60 Hz by default). Feed game commands
before a tick and render snapshots/interpolate separately. Reuse
FixedStep2D to turn elapsed frame time into bounded fixed steps. Use
consistent world units: center and half-size in units, velocity in
units/second, gravity in units/second squared, positive mass in kilograms
or a consistent game unit; zero denotes static. Teleport rejects overlap
with matching solids. Use symmetric category/mask filters for layers.
Body IDs are scoped to one world; don't pass them between worlds.

## Behavior and limits

- Semi-implicit gravity; instantaneous impulses; normal restitution and
  bounded Coulomb-style tangential impulses. Low-speed impacts do not bounce
  below the configurable threshold. The larger bounce and smaller friction
  of the pair are used.
- Swept AABB between moving bodies, not just against static walls.
  Earliest contact first; equal times use stable ID order. Face-touch
  without inward motion is not a hit. Geometric corner grazes with no
  positive-area crossing are not contacts.
- Read committed per-tick impact data from contacts(). Copy what you need
  before the next successful tick or successful mutation. Rejected mutations
  retain the previous contact view. On a failed tick, world
  state and the last committed event list stay unchanged; the returned
  report has zero newly committed events. A host should stop/report or
  explicitly recover, not spin retrying a failed step.
- No heap allocation in tick after construction; buffers are reserved
  when creating a world. Default body cap 96 and contact cap 128, each
  configurable (max 256 and 512). Pair scanning is quadratic per impact;
  this favors bounded arcade scenes, not crowded levels.
- Floating-point determinism is tested for equivalent command/tick streams
  in one build. Cross-architecture lockstep, save/restore rollback, network
  play, and thread safety are not promised.
- Only axis-aligned boxes, no rotation, curved/convex shapes, joints,
  sensors, general-purpose sleeping, warm-started manifolds, or 3D.
  Coincident/conflicting constraints can hit the contact budget; test your
  scene before shipping. This is not a general-purpose rigid-body solver.
- Ghost Circuit still uses its original replay-compatible kinematic code.
  This release does not change races, replay formats, or personal bests.

## Optional grounded crates

Set Config::grounded_stacks = true for arcade stacks on flat supports.
This recognizes stationary, horizontally overlapping boxes resting in a
chain rooted at a static collider (or the corresponding orientation
for horizontal/inverted cardinal gravity). Collision masks apply at each
link. Unsupported or moving crates use the normal dynamics path. With zero
or diagonal gravity the feature is inactive.

The support graph is computed from geometry every tick, in gravity order,
not from creation order or saved sleep flags. A support removed between
ticks takes effect on the next tick. Gravity is applied once at tick
start, so a support displaced mid-tick can delay falling until the next
tick. A falling body hitting a stationary supported chain along gravity
responds as if it hit the static floor: the chain carries the normal load,
does not receive tangential impulse, and is not bent or tipped. Side
impacts and airborne pairs still use ordinary mass response. This is a
deliberate arcade rule, not a general contact manifold or dense-pile
solver. Step::resting_bodies counts supported dynamic bodies at tick start
(not static roots);
they do not generate fake per-tick impact events.

The verification tower has 12 dynamic boxes. With a 24-impact budget,
the same initial fixture rejects its first tick with the feature off.
With the feature on it holds all 12 positions for 6,000 ticks with
no impacts or rejected ticks. Tests also cover drop, wake, floor removal,
filtering, horizontal gravity, and airborne momentum.

## Physics Workbench (Windows, CPU only)

Build from tests/2d with BLACK_2D_PHYSICS_WORKBENCH=ON. Run
black_2d_physics_workbench.exe. There are four live scenes:

1. Three materials fall from the same height and bounce differently.
2. A 1-mass box hits a 3-mass box in an elastic collision.
3. A box moving 150 world units in one tick cannot cross a 2-unit wall.
4. A falling crate settles on a tower; Enter kicks the top crate.

Space pauses; N advances exactly one tick while paused. Enter adds an
impulse to the first actor, R resets the scene and Escape exits. The
contact count and last-step hit normals are debug views. The executable
does not read or write user files or require a GPU. Pass --smoke for a
non-visible test through the actual window procedure and paint path.

## 2D physics follow-up (2026-12-17)

This is the legacy axis-aligned path. The native Workbench now also has [rotating crates (key 5) and the separate Impact Lab](rigid_contacts2d.md). The rotating path is discrete; the thin-wall sweep described above is still on the legacy path.

## Rotating CCD follow-up (2026-12-17)

Workbench key 6 now compares [rotating CCD on and off](rotating_ccd2d.md). It is opt-in and separate from the existing swept-AABB tests.
