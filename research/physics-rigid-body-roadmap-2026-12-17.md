
# Black Engine physics: evidence, decisions and gates (2026-12-17)

This is the follow-up to [historical physics and destruction research](05-physics.md),
not a replacement for it. Scope: game-grade rigid bodies on modest CPUs. Do not
equate a visually plausible demo, exact engineering simulation, and a
cross-platform deterministic network simulation. They have different constraints.

## Sources and findings

| Primary source | What it supports | What it does not establish |
|---|---|---|
| [Box2D collision documentation](https://box2d.org/documentation/md_collision.html) | Geometry/shapes, contact manifolds, distance/shape casts, time-of-impact queries and a dynamic AABB tree are separable pieces. Polygon contacts can supply two points. | That all collision pairs or motion, including large rotations, have perfect CCD. |
| [Erin Catto: Solver2D](https://box2d.org/posts/2024/02/solver2d/) and [2005 temporal coherence talk](https://box2d.org/files/ErinCatto_IterativeDynamicsSlides_GDC2005.pdf) | Sequential impulses with accumulated clamping and cached impulses are a sensible baseline. Substepping with local anchors, soft constraints and relaxation is a separate later experiment. A two-point block solve can improve certain stacking cases. | That Black Engine should clone Soft Step or that the most complex solver wins per CPU millisecond. |
| [Small Steps in Physics Simulation, Macklin et al., SCA 2019](https://diglib.eg.org/items/322424d5-a24f-490a-a6bb-542233852032) and [authors' paper](https://mmacklin.com/smallsteps.pdf) | In the tested XPBD cases, dividing a visual step into smaller steps with fewer iterations reduced constraint error/damping versus taking more iterations in one big step. | Universal superiority across games, solver types, world sizes, or equal wall-clock cost. Collision work matters. |
| [Box2D simulation documentation](https://box2d.org/documentation/md_simulation.html) | Fixed-step simulation, substeps, material response, per-contact events, selective CCD and repeatable ordering/FP configuration. | That the caller's scripts, entity lifecycle or replay serialization automatically become deterministic. |
| [Erin Catto: Determinism](https://box2d.org/posts/2024/08/determinism/) | Distinguishes repeatability within one build, across thread counts, across platforms and after rollback; test sleep tick and transform hashes rather than relying on observation. | That equal initial poses are a complete snapshot once caches, sleep and constraints are present. |
| [Box2D: Simulation Islands](https://box2d.org/posts/2023/10/simulation-islands/) | Contacts/joints form independent graphs useful for solving, sleeping and waking; parallel insertion order is a determinism hazard. | That CPU parallelism is a win before profiling. |
| [Jolt architecture](https://jrouwe.github.io/JoltPhysics/), [GDC author notes](https://jrouwe.nl/architectingjolt/ArchitectingJoltPhysics_Rouwe_Jorrit_Notes.pdf), and [Jolt PerformanceTest](https://github.com/jrouwe/JoltPhysics/blob/master/Docs/PerformanceTest.md) | A grounded 3D baseline with broad/narrow phases, islands, sleep, determinism constraints and repeatable scenes. | A basis for extrapolating any measured Jolt numbers to THINKCOCO without running the workload there. |

## Decisions for Black Engine

1. **Keep the three workloads separate.** Ghost Circuit keeps its original
   replay-compatible kinematic path. Axis-locked arcade bodies retain the
   translation-only swept AABB path (including fast thin-wall checks). New,
   slower rotating crates opt into the rotating-rectangle module.
2. **Implement and test the gap, not a feature list.** Replace one-point impact
   response for the test world with SAT plus edge clipping, persistent face
   features, bounded warm starts, normal and Coulomb-limited tangent impulses,
   separate position correction, and true body/body contacts. Aim for a corner
   landing that tips and settles and a crooked stack that responds to a kick.
3. **A/B using the same inputs.** Compare 1/2/4 substeps with the same configured
   iteration budget. Log peak depth, settle time and tail timing. Because
   detection repeats, identical iteration counts do not imply equal cost.
   Keep the default conservative until target scenes justify retuning.
4. **Broaden coverage before optimizing.** Fixtures: edge/vertex kissing and
   separation; corner/flat landings; mixed masses and crooked piles; removing
   support; fast thin-wall paths; invalid inputs and small overlaps; replay
   sequences and hashes. Track p50/p99 CPU tick time, peak depth/correction,
   memory, pair/constraint counts and missed impacts. Add broadphase tree and
   sleeping/islands only when representative CPU measurements justify them.
5. **Use Box2D/Jolt as references, not unmeasured trophies.** Compare a pinned
   Box2D build on the same scenes, units, compiler, hardware and camera-free
   timing harness, then evaluate own versus library-backed 2D for a game
   release. Benchmark Jolt before promising a native 3D solver. Defer GPU
   rigid bodies, destruction, ragdolls, rollback and deformables.

## Boundaries and future gates

- Current rotating path is discrete, fixed-rate, single-thread and box-only.
  No claim of rotating continuous detection, joints, arbitrary convex shape
  support, cross-platform lockstep, network rollback or a scalable pile solver.
- Next acceptance scene for rotating CCD: vary speed, angular speed and wall
  thickness independently; verify misses against a higher-resolution reference.
  Do not disable the existing translation-only fast path to pass the new demo.
- Next scale benchmark: separate collision detection, constraint solve and
  debug drawing; measure sparse scenery, dense piles and sustained load on
  modest CPUs. Keep network and graphical timing out of solver measurements.
- For durable replays explicitly version the simulation, command ordering,
  material rules and snapshot/cache format before introducing backend selection.

See [implementation and current test evidence](../docs/2d/rigid_contacts2d.md).

## Rotating CCD follow-up (2026-12-17)

The first [rotating CCD milestone](../docs/2d/rotating_ccd2d.md) is verified for a fast toss and pure rotation against static walls, with an analytic and sampling regression. The larger speed/thickness/cost matrix remains a separate gate.

### Moving-box CCD milestone

An opt-in CPU reference now detects a rotating or translating dynamic pair
before the boxes cross. The [side-by-side Workbench comparison](../docs/2d/rotating_ccd2d.md#moving-crates-experimental-room-7)
uses identical bodies and inputs. It also provides a reproducible future
hardware parity case: check hit/limit classification, full-tick impact fraction,
signed velocity, and left/right ordering, with acceleration and fallback status
reported separately. No GPU backend or parity result exists for this milestone.

Next: process the remaining substep with a bounded event loop, cover persistent
initial contacts, and measure sparse/dense cost before enabling CCD by default.

### Finish-the-tick milestone

The bounded [remaining-time mode](../docs/2d/rotating_ccd2d.md#finish-the-tick-experimental-room-8)
keeps the original impact time but advances the post-impact drift. A two-wall
fixture fits three impacts in one tick, and the solver reports time left
unspent when the configured budget is reached. This does not resolve
persistent initial contacts continuously. Next: isolate a resting and
re-impacting pair, test simultaneous events and gather cost under sparse
and dense loads before larger scenes or a GPU implementation.

### Initial-contact milestone

The optional [pre-drift pass](../docs/2d/rotating_ccd2d.md#touching-at-the-start-experimental-room-9)
handles a fast crate already flush against a wall before any pose is advanced.
The same pair can later break contact and re-hit. The pass deliberately does
not reinterpret a separated pair as touching using the wider discrete
manifold skin. Next: isolate rotational re-entry and simultaneous-contact
fixtures and measure the cost of the extra pair pass before larger scenes.


### Contact gather scale experiment (2026-12-18)

The opt-in [sorted contact gather](../docs/2d/rotating_ccd2d.md#contact-gathering-sparse-scene-cpu-profile)
and reproducible CPU benchmark separate eligible pair counts from
whole-tick timings. Sparse layouts benefit, the single-axis negative
control regresses, and the contact-heavy fixture largely keeps its solver
cost. Keep the experiment off by default. Compare an axis-selection or
small-scene fallback against these same controls before integrating it;
profile the moving time-of-impact planner independently. Rotational
re-entry, simultaneous-contact ordering and hardware parity remain open.


### Adaptive axis follow-up (2026-12-18)

The opt-in [adaptive contact axis](../docs/2d/rotating_ccd2d.md#adaptive-contact-axis)
fixes the one-axis negative control: 2,016 coarse pair checks per tick
became zero and median tick time fell from 7.1 to 1.5 us versus fixed x.
Warehouse and settling-stack timings were nearly unchanged. Keep defaults
unchanged pending larger and clustered scene measurements; the extent rule
can pick the wrong axis when a far-off body skews the range. Next, measure
the separate moving time-of-impact candidate scan with active impacts,
and keep rotational re-entry and simultaneous-contact correctness as
separate acceptance tests.


### Active moving CCD profile (2026-12-18)

A reproducible [moving CCD workload profile](../docs/2d/rotating_ccd2d.md#moving-ccd-workload-profile)
separates planner visits and actual sweep calls from contact-gather checks.
With 96 bodies and four completed impacts, five plans visit 22,800 pairs
but run only 14 sweeps. With zero impacts, there are still 4,560 visits
despite zero sweep calls. These counts motivate a conservative moving
candidate index and an exact parity check against the all-pairs reference.
Avoid interpreting whole-tick timing as isolated planner time. No solver
defaults, collision behavior or GPU support changed in this milestone.


### Indexed moving CCD follow-up (2026-12-18)

The opt-in [swept candidate index](../docs/2d/rotating_ccd2d.md#indexed-moving-ccd-planner)
preserves the reference search order and sweep calls in the tested scenes.
The 96-body, four-impact benchmark cut planner visits from 22,800 to 17
and median whole-tick time from 98.2 to 55.1 us in paired runs. Both paths
still make 14 full sweeps. This closes the sparse active workload
experiment; measure genuinely dense, sustained collisions and index
fallback costs before changing defaults. Rotational re-entry from initial
overlap and insertion-order sensitivity for simultaneous contacts remain
separate correctness milestones.


### Dense CCD gate (2026-12-18)

The [sustained pile and converging burst](../docs/2d/rotating_ccd2d.md#dense-sustained-load-acceptance-profile)
now run exact parity over multiple ticks, including live fallback.
The 88-body pile cut ordered planner visits by 8.1x but got slightly
slower overall. It left drift unfinished in 99 of 180 ticks under both
paths. The wide swept bounds of the 64-body burst forced 11 fallbacks
in 53 plans; almost the entire nominal burst drift remained unspent.
Keep H-024 off by default. For H-026, classify repeated limit outcomes
by pair and time progress and compare bounded remedies on these same
fixtures, holding the sparse timing and replay gates fixed. Raising
budgets across the board is not a substitute for tracking missed drift
and p99 together.


### Cap progress experiment (2026-12-18)

The [cap trace and deferred boundary](../docs/2d/rotating_ccd2d.md#cap-telemetry-and-deferred-impact-boundary)
identify the stopping pair and separate the chosen boundary from the
committed pose. The opt-in version uses the already computed safe drift
when an impact would exceed the event budget. The double-wall fixture
advances 51% rather than 17% without an extra bounce. The dense pile
recovers about 5.34 tick equivalents over 180 ticks, but the converging
burst has almost no such progress available. Keep the experiment off by
default. Next isolate the repeated sweep-limited pair from the pile and
compare tighter conservative angular advancement or bounded horizon
splitting against the same drift, p99, and no-tunneling gates.


### Local rotational bound (2026-12-18)

Captured the recurring floor/crate pair from the pile and replayed the
exact pre-sweep input. The [local projection certificate](../docs/2d/rotating_ccd2d.md#tighter-conservative-bound-for-small-rotations)
classifies this near miss in 13 evaluations instead of clipping the
horizon at 8.88% after 48. In the pile, sweep caps fell from 45 to 11
and unspent drift from 79.165 to 41.525 tick equivalents. Converging
burst outcomes were unchanged and timings modestly worse. Keep both
this bound and deferred advancement experimental. The remaining
convergence problem is predominantly event throughput in that burst;
investigate narrowly grouped simultaneous contacts before changing
global budgets. Preserve analytic timing and default replay outputs.

### H-028: Separate simultaneous contacts from cap pressure

Exact ties are already solved together; merely close clock times are not
a safe grouping criterion. The instrumented burst repeated just one selected
pair per one-substep insertion-order run despite nearly a dozen unfinished
ticks. Four substeps did not cure this stress case. Next reproduce the
four-substep sweep/manifold disagreement (forward tick 3, pair 6/13), then
measure whether fewer redundant constraints or safer solver scheduling
help dense workloads without changing the existing sparse/replay gates.
See [timed contact diagnostics](../docs/2d/rotating_ccd2d.md#h-028-timed-contact-diagnostics).

### H-029: Recover a timed corner without widening all contacts

The captured mismatch comes from an empty clipped edge at a near-touch
corner, not a lost broad-phase pair. A strictly distance-bounded closest
feature restores one response on an opt-in timed path. The four-substep
burst still exhausts budgets; do not promote the option on throughput
grounds. Start-contact corners and denser solver scheduling are separate.
See [corner recovery](../docs/2d/rotating_ccd2d.md#h-029-recover-a-selected-separated-corner).

### H-030: Handle the initial near-contact corner without an early hit

Apply the distance-bounded fallback in the opt-in prepass only for
approaching separated corners the sweep would already classify as initial.
The larger gap still reaches a positive-time hit; static masks, replay and
dense diagnostics stay unchanged. Next isolate a rotating pair that starts
in contact, genuinely separates and re-enters within the same substep. Keep
that distinct from contact that never breaks and validate against dense
sampling before proposing a certified sweep change.
See [initial corner recovery](../docs/2d/rotating_ccd2d.md#h-030-recover-an-approaching-corner-at-time-zero).

### H-031: Retry the rotating sweep after proven release

A positive fixed-axis separation certificate can safely leave the
initial skin and let ordinary CCD look for the later hit. Initial
overlap and continuously touching motion still need independent handling.
New regressions cover the analytic rotating return at 71.8% of a tick,
a counter-rotating pair, both orientations and bounded failure. The
timed corner fallback no longer depends on profiling. Defaults stay
unchanged. See [certified release](../docs/2d/rotating_ccd2d.md#h-031-resume-a-sweep-after-a-certified-release).

### H-032: Certify the open interval after an exact touch

A nonnegative start and strictly positive end of the concave bound certify
the open interval without absorbing a negative initial gap. The exact-touch
rotation catch is covered by 24 analytic orientations and full-world checks.
Dense diagnostics match H-031. Next isolate overlap that persists after initial
position correction, without treating that overlap as free drift; keep the
certificate and default CCD behavior unchanged unless those tests justify a
separate policy. See [exact-touch release](../docs/2d/rotating_ccd2d.md#h-032-extend-certified-release-to-exact-touch).
