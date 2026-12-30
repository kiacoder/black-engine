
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
contact, and fractions are measured on the configured substep timeline. This mode stops at the selected impact.
[Room 8](#finish-the-tick-experimental-room-8) demonstrates bounded advancement through the remaining time. Keep the experimental mode opt-in.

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

## Touching at the start: experimental room 9

Press **9**, then **Enter**, or launch with --touching. The crate begins
flush against a thin wall, moving toward it. The old remaining-time path
ignores an initial sweep contact and ends on the far side (center x=+1.725).
The pre-drift pass resolves the contact at time zero and lets the crate
rebound for the full tick (center x=−2.275). Rooms 1–8 remain available.

Enable Config::initial_contact_pass with moving CCD and a continuation budget.
The optional pass runs after the gravity kick, before the first prediction
of a substep. It gathers manifolds at the narrow CCD skin, does not warm
start these impulses, and leaves subsequent event detection enabled. Static
pairs participate in this prepass only if static_ccd is enabled. Touching
pairs do not use up the later impact budget or set first_impact;
ccd_initial_pairs counts the manifolds offered to the prepass, including
resting and separating contacts. An actual gap outside the CCD skin is still
tested by the sweep. The same pair can separate, then register a new timed
hit later in the tick.

This adds a bounded extra pair pass per substep and does not guarantee
arbitrary rotational re-entry from initial overlap, simultaneous-contact
ordering, or general stack stability. The regression fixtures cover thin-wall
tunneling, a separating crate, a tiny positive gap, a later re-hit after an
intervening bounce, the reverse-order dynamic pair, and a 6,000-tick rest.

Verified on THINKCOCO: Windows CTest 25/25, Ubuntu GCC ASan+UBSan all six targeted suites, and both canonical CLI golden hashes unchanged. The single resting crate stayed within 0.000273 world units vertically over 6,000 ticks on both builds; residual spin and vertical speed are not zero. Native Room 9 uses the same initial-contact fixture.


## Contact gathering: sparse-scene CPU profile

The original fixed-axis profile opted in with `rigid::Config::sorted_contact_gather = true`. This sorts
conservative x-axis bounds before testing contact pairs, including the
optional pre-drift gather. It still uses the original coarse check, the
same manifolds and contact solve, and sorts accepted manifolds back into
the original body-ID order. `Step::pair_checks` now counts pairs handed to
the coarse check, not interval comparisons. The moving time-of-impact
planner is unchanged and still scans all pairs unless its separate index is enabled. The original profile used an opt-in flag; this does not add GPU support or make simultaneous contacts
independent of insertion order.

Run the `black_2d_contact_gather_tests` executable normally for parity.
In the original fixed-x profile, baseline and indexed paths
run identical scenes side by side and alternate which runs first on each
tick. Timing includes the entire simulation tick, not validation or
rendering. On THINKCOCO, MSVC Release, one substep, 600 ticks per scene,
three runs (median of each run's p50/p99, in microseconds):

| Scene | Bodies | Pairs checked per tick, baseline / indexed | p50 baseline / indexed | p99 baseline / indexed |
|---|---:|---:|---:|---:|
| Sparse warehouse, discrete | 64 | 2,016 / 224 | 7.6 / 2.9 | 20.5 / 7.8 |
| Sparse warehouse, event CCD enabled, no timed impacts | 64 | 4,032 / 448 | 19.9 / 9.5 | 31.8 / 16.0 |
| Vertical aisle, all x bounds overlap | 64 | 2,016 / 2,016 | 6.2 / 7.1 | 17.2 / 19.7 |
| Settling stacks, solver-heavy | 37 | 666 / 126 | 31.3 / 30.4 | 117.6 / 108.2 |

The warehouse gets 9x fewer pair checks and about 2.6x lower median tick time
in discrete mode. The aisle gets no culling and was slower in all three
runs. The stack gains are small despite substantially fewer pair checks.
These are small, standalone CPU measurements, not a frame-time budget.
Regression checks exact body state, ordered contacts, warm-start reuse
and CCD telemetry in each insertion order, including sweep and event
limits, and scenes near the coordinate bound. This compares algorithms
*within* a build, not cross-compiler lockstep.


### Adaptive contact axis

With `sorted_contact_gather` enabled, set
`contact_gather_axis = ContactGatherAxis::adaptive` to sort on the axis
where body centers span the widest range (x on ties). Worlds with at most
eight bodies use the all-pairs loop instead. The fixed-x and explicit
all-pairs reference paths remain available. Axis selection is recomputed for each
gather; it is a cheap heuristic, not a guarantee of choosing the axis with
fewer overlaps. The eight-body cutoff is a small-world policy, not a tuned
hardware threshold. The time-of-impact planner is still unchanged.

Run `black_2d_contact_gather_tests --benchmark` to compare all-pairs with
adaptive, or `--benchmark-vs-x` to compare fixed-x with adaptive. The
three-run THINKCOCO MSVC Release comparison below is fixed-x versus
adaptive: 600 identical ticks per scene and medians of the three run-level
p50/p99 values. Times are whole CPU tick times, excluding validation and drawing.

| Scene | Pairs checked per tick, fixed x / adaptive | p50 (us) fixed x / adaptive | p99 (us) fixed x / adaptive |
|---|---:|---:|---:|
| Sparse warehouse, discrete | 224 / 224 | 2.7 / 2.7 | 3.9 / 3.6 |
| Sparse warehouse, CCD enabled, no timed impacts | 448 / 448 | 8.8 / 8.9 | 14.7 / 14.8 |
| Vertical aisle, discrete | 2,016 / 0 | 7.1 / 1.5 | 9.2 / 1.9 |
| Settling stacks, discrete | 126 / 126 | 30.2 / 30.3 | 35.1 / 35.5 |

The aisle has no actual contacts; zero means every pair was excluded by
the conservative y bounds before the original coarse check, not that
the engine did no work. The adaptive path improves this negative control
without noticeably changing these warehouse or stack medians. A
horizontal mirror, the eight/nine-body cutoff, static-only scenes,
real rotating and translating CCD impacts, and the original budget and
coordinate-limit tests guard parity against all-pairs. Identical
insertion order is used within each comparison, then both variants are
tested again with reversed insertion. This is not a GPU solver.


### Moving CCD workload profile

Set `Config::profile_moving_ccd=true` to populate
`Step::moving_ccd_work`. It counts each prediction plan, every index pair
visited in that plan (before eligibility/AABB checks), and every call to the
rotating sweep that survives those checks. It does not count the legacy
static-only sweep or the contact-gather loop. Failed ticks still return
an empty step. Profiling is off by default; no clock reads or per-pair
instrumentation run in the default path. The counters do not alter pair
order, impacts, time budgets, or state.

Run `black_2d_ccd_profile_tests --benchmark` for CSV. One measured tick
per fresh scene, excluding setup, allocation at construction, readback
and rendering. Profiling is off on timed ticks and on for a separate
identical tick. One substep, adaptive contact gather, moving CCD with event
continuation, zero gravity; each active lane has two fast crates with
staggered impact times. Other crates move slowly in a separated grid.
THINKCOCO MSVC Release, 50 warmup ticks and 600 timed ticks per case,
three runs; times are the medians of the run-level p50/p99, in microseconds.

| Bodies | Timed impacts | Plans | Planner pair visits | Sweep calls | Contact pair checks | p50 / p99 (us) |
|---:|---:|---:|---:|---:|---:|---:|
| 16 | 0 | 1 | 120 | 0 | 16 | 1.1 / 1.2 |
| 16 | 1 | 2 | 240 | 2 | 19 | 3.2 / 4.5 |
| 16 | 4 | 5 | 600 | 14 | 134 | 11.2 / 13.9 |
| 64 | 0 | 1 | 2,016 | 0 | 448 | 12.9 / 14.9 |
| 64 | 1 | 2 | 4,032 | 2 | 631 | 23.9 / 28.8 |
| 64 | 4 | 5 | 10,080 | 14 | 1,142 | 56.8 / 62.2 |
| 96 | 0 | 1 | 4,560 | 0 | 672 | 20.2 / 22.3 |
| 96 | 1 | 2 | 9,120 | 2 | 1,519 | 45.9 / 49.8 |
| 96 | 4 | 5 | 22,800 | 14 | 2,774 | 109.6 / 125.7 |

This measures whole ticks, not planner-only wall time. It shows repeated
all-pairs scans even when only a few sweeps execute, rather than proving
which stage consumes what fraction of time. The 96-body case is the current
capacity ceiling, not a claim about larger scenes. A subsequent candidate
index must preserve the earliest safe stop, sweep-versus-event cap semantics,
and state and contacts relative to the original pair order.


### Indexed moving CCD planner

Set `Config::index_moving_ccd=true` to opt in on the moving CCD path.
Each plan computes an AABB over the center's full predicted segment,
expanded by the body's circumscribed radius and a full skin per body.
This covers intermediate rotation and leaves rounding slack relative to
the narrower pair test. A one-axis interval sweep on the widest center
travel extent, with an overlap test on the other axis, collects
candidates. Candidates are sorted back into the reference body-pair
order. The original filter against the progressively shortened earliest
fraction and the original sweep/tie logic still run. The index is rebuilt
after each solved event from the next snapshot; it never reuses stale
post-impact velocities. Worlds of eight bodies or fewer skip indexing.
If more than half of all potential pairs would survive the conservative
overlap test, the partial list is abandoned and the all-pairs loop runs.
This bounds candidate storage but does not guarantee a dense-scene speedup.

Opt-in profiling adds `indexed_plans` and `dense_fallbacks`.
`pair_visits` means visits in the original ordered planner loop, not
every interval comparison, bound construction, or sort operation.
Use `black_2d_ccd_profile_tests --benchmark-index` for paired A/B CSV.
For each case, 50 warmup ticks and 600 timed fresh-world ticks per variant
alternate timing order. THINKCOCO, MSVC Release, three runs. Values below
are medians of run-level p50/p99, in microseconds, on the same scenes as above.

| Bodies | Timed impacts | Planner visits, all-pairs / indexed | Full sweeps, both | p50 all-pairs / indexed (us) | p99 all-pairs / indexed (us) |
|---:|---:|---:|---:|---:|---:|
| 16 | 4 | 600 / 17 | 14 | 11.2 / 10.8 | 13.1 / 12.1 |
| 64 | 4 | 10,080 / 17 | 14 | 51.7 / 34.2 | 77.0 / 54.8 |
| 96 | 0 | 4,560 / 0 | 0 | 18.5 / 8.7 | 36.1 / 13.9 |
| 96 | 1 | 9,120 / 2 | 2 | 42.0 / 25.0 | 52.4 / 31.7 |
| 96 | 4 | 22,800 / 17 | 14 | 98.2 / 55.1 | 145.2 / 84.1 |

These are sparse scenes with local impacts, not a dense-pile claim. Tests
compare exact body state, ordered contacts, first impact, and all solver
limits against the reference within each build. They include simultaneous
candidate ties, pure spin near a thin static wall, both limit types,
1/2/4 substeps, reversed insertion, small/dense fallbacks, and 160 seeded
scenes near the coordinate bounds. They do not prove insertion-order
independence or GPU equivalence. Defaults are unchanged.


### Dense sustained-load acceptance profile

Run `black_2d_ccd_profile_tests --benchmark-load` to compare all-pairs
and indexed moving CCD for multiple consecutive ticks. Both use a
single substep, a four-event cap, the same original sweep budget,
adaptive contact gathering and the initial-contact pass. The 88-body
enclosure has 84 mixed-mass crates, a floor, two walls and a ceiling.
It runs gravity and an off-center impulse every twelve ticks to keep
the pile active. The 64-body converging burst starts with fast crates
moving toward one another; it exercises genuine dense fallback, not
just overlapping static bounds. The two paths are tested in the same
body insertion order, then tested again with both orders reversed.

THINKCOCO MSVC Release, three benchmark invocations. Each invocation
times four 180-tick pile runs and 24 twelve-tick burst runs per variant,
after one untimed warmup sequence. A/B timing order alternates; profiling
and state comparison are outside timed ticks. Work counts below are
from one untimed sequence per fixture; timings are medians of the three
invocation-level p50/p99 values, in microseconds.

| Fixture | Planner visits, all-pairs / indexed | Full sweeps, both | Dense fallbacks / plans | p50 all-pairs / indexed (us) | p99 all-pairs / indexed (us) |
|---|---:|---:|---:|---:|---:|
| Jostled pile, 180 ticks | 2,342,736 / 287,951 | 259,929 | 0 / 612 | 697.5 / 726.8 | 1,622.2 / 1,633.5 |
| Converging burst, 12 ticks | 106,848 / 53,037 | 11,130 | 11 / 53 | 1,170.8 / 1,292.2 | 2,301.8 / 2,881.9 |

The index preserves each tested tick's positions, velocities, ordered
contacts, exact time-of-impact telemetry and work limits but does not
improve these whole-tick timings. The pile resolves 432 impacts and
reports 45 sweep-cap stops plus 54 event-cap stops: 99 of 180 ticks
leave some drift unfinished, totaling 79.165 tick equivalents. The
burst reports 3 sweep and 9 event stops across 12 ticks, totaling
11.350 tick equivalents of unspent drift. This is measured in the
current solver's reported nominal time, not an FPS measure; velocity
updates already applied are not undone. This adversarial test is a
reason to keep experimental CCD and indexing opt-in, not evidence that
ordinary gameplay loses the same amount of drift. No universal crossover
or default-selection claim is made from these two stress fixtures.


### Cap telemetry and deferred impact boundary

In event mode, `profile_moving_ccd=true` fills at most one
`Step::ccd_caps` record per configured substep. A nonzero pair of body
IDs identifies a recorded cap. Each record contains the sweep/event cap
type, selected pair and its sweep evaluation count, and three absolute
tick fractions: where the current plan began, the selected boundary,
and the pose actually committed. This distinguishes no useful forward
boundary from safe movement discarded by the event cap. It does not
track every rejected pair or profile the legacy clipping path.

Optionally set `advance_to_deferred_impact=true` with
`initial_contact_pass=true`. If the event budget runs out, the solver
can advance to the same earliest boundary a normal impact would use,
leave the impact unresolved, and invalidate contacts published from the
old pose. It applies no extra impulse, does not claim the event as a
hit, and does not increase either budget. A later substep's prepass can
resolve the deferred pair. A limited sweep still stops at its certified
pose and never becomes an impact. Default behavior is unchanged.

At 600 units/s in the two-wall test with one allowed event, the previous
path stops at the first bounce about 17% through the tick. The experimental
path commits to the second wall at about 51%, leaving 49% rather than
83% of the tick unspent. The crate has not bounced off that wall yet;
the next tick's prepass resolves it before more drift. The unrelated
witness advances to the same time. Both wall insertion orders pass.

Run `black_2d_ccd_profile_tests --benchmark-progress` on the H-025
stress fixtures, with indexing off in both variants. Each variant starts
with identical initial states and local impulses; poses diverge after
the first changed cap. On THINKCOCO, MSVC Release, three benchmark
invocations, the timings are medians of the invocation-level p50/p99
values (us). Work counts describe one untimed sequence per fixture.

| Fixture | Unspent drift equivalents, old / deferred | Sweep caps, old / deferred | Event caps, old / deferred | p50 old / deferred (us) | p99 old / deferred (us) |
|---|---:|---:|---:|---:|---:|
| Jostled pile, 180 ticks | 79.165 / 73.825 | 45 / 56 | 54 / 43 | 704.4 / 556.0 | 1,653.9 / 1,620.0 |
| Converging burst, 12 ticks | 11.350 / 11.353 | 3 / 5 | 9 / 7 | 1,281.5 / 1,259.2 | 2,464.3 / 2,422.4 |

On the baseline pile path, the event caps leave 4.685 tick equivalents
of already certified progress unused; one pair alone is selected for
17 sweep caps. In the baseline burst, only 0.011 tick equivalents are
available at event caps. The option helps the pile modestly, barely
changes drift in the burst, and is not a dense-CCD fix. Timing includes
different numbers of resolved impacts (pile: 432 vs 364), so it is not
a same-work speedup. Keep defaults unchanged.


### Tighter conservative bound for small rotations

The repeatedly capped pair was crate 11 against floor 85 in the
88-body jostled pile. A captured pre-sweep pose and motion are pinned
in `ccd_tests.cpp`. The default sweep uses 48 SAT evaluations and
certifies only 8.88% of that horizon. The opt-in local bound proves the
entire horizon separated in 13 evaluations. An independent floor-gap
calculation finds roughly 0.000918 units of clearance at the end.
The same input with a small increase in downward translation hits
instead, at a positive gap within the standard sweep skin.

Set `Config::tight_moving_ccd=true` to opt in on moving CCD, or pass
`SweepBound::local_projection` to the rectangle sweep. After eight
unsuccessful evaluations, every fourth iteration may try a larger
prefix on a fixed separating axis. This happens only when the old
bound certifies less than half the remaining horizon and the total
remaining absolute angular displacement is at most 0.125 radians.
The support projection of every vertex is bounded by its linearization
plus half the rotational acceleration bound times elapsed time squared.
The maximum of those linearized supports is convex, giving a concave
lower bound on separation, so positive endpoint margins certify the
whole interval. Eight bounded bisection probes may extend the safe
prefix; none is a SAT evaluation or extra impact. The original safe
advance remains valid if the new certificate cannot improve it.
This option does not change legacy static CCD, initial-overlap handling,
or the default sweep budget.

Run `black_2d_ccd_profile_tests --benchmark-tight` to compare against
the original bound on identical starting states and local impulses,
with indexing and deferred advancement both off. Later trajectories
can diverge. THINKCOCO MSVC Release, three invocations, medians of
run-level p50/p99 (us). Work counts describe one untimed sequence.

| Fixture | Sweep caps, reference / local | Event caps, reference / local | Unspent drift equivalents, reference / local | p50 reference / local (us) | p99 reference / local (us) |
|---|---:|---:|---:|---:|---:|
| Jostled pile, 180 ticks | 45 / 11 | 54 / 44 | 79.165 / 41.525 | 665.2 / 645.1 | 1,810.3 / 1,859.1 |
| Converging burst, 12 ticks | 3 / 3 | 9 / 9 | 11.350 / 11.350 | 1,185.4 / 1,255.2 | 2,826.2 / 3,071.9 |

The pile leaves less drift unfinished, but the local bound does not
help the converging burst and adds work. Keep it opt-in. The captured
regression checks direct sweep argument reversal, the world setting,
a perturbation into real contact, and 128 seeded near-grazing motions.
The separate 160 crossing trajectories check both sweep modes; sampling
is a regression check, not a proof of arbitrary trajectories.

## H-028: Timed contact diagnostics

Run `black_2d_ccd_profile_tests --diagnose-contacts` for CSV with symmetric
and offset three-body impacts, the 64-box converging burst, and the 88-body
jostled pile. The burst and three-body runs include 1 and 4 substeps as a
sensitivity check, not an independent reference solver. All runs reverse
insertion order as a second check, use four continuation events per substep,
and enable the H-027 bound.

With `profile_moving_ccd` on, `Step::ccd_contact_work` reports timed solves,
gathered manifold pairs, multi-pair solves, missing selected pairs, repeated
selected pairs within a substep, and minimum or zero clock advance. A repeat
can be a real re-impact. A gathered companion can be resting or merely within
the discrete contact skin, so this is not a count of simultaneous TOIs.
The initial prepass, terminal miss and unresolved caps are excluded from
these solve counters. Existing cap traces are separate.

- The symmetric three-box hit resolves both gathered pairs in one timed
  solve, with no discarded movement in either insertion order. The
  independent-lane regression shows that tied hits fit a one-event budget;
  a 0.03-unit lane offset keeps the second hit separate and exhausts it.
- In the 12-tick burst at one substep, forward/reversed order selected
  41/48 timed stops, with just 1/1 repeated pair selections within a
  substep and no zero-advance solves. Every timed solve already gathered
  multiple pairs. Unspent movement was 11.350/11.346 tick equivalents.
- The one-substep jostled pile had 391/418 timed solves, 14/40 repeats,
  and 41.525/53.032 unspent tick equivalents. No selected pair was
  missing in these one-substep pile or burst runs.
- Four substeps left 10.917/9.744 tick equivalents unspent in the burst.
  The forward run had one selected pair missing from the discrete gather:
  tick 3, IDs 6 and 13. Reproduce this specific sweep/manifold disagreement
  before changing event accounting. It did not dominate the one-substep burst.

The dense results are insertion-order sensitive. Do not treat smaller
advance fractions as license to merge distinct hits. These are CPU
diagnostics and tests only; solver order, budgets, and defaults are unchanged.

## H-029: Recover a selected, separated corner

The captured tick-3 pair had a maximum SAT gap of 0.00004048 world units
but a Euclidean corner gap of 0.00005228. The sweep used SAT to report
near-touch; edge clipping returned an empty manifold. A separate two-box
diagonal test reduces this to one selected impact that formerly let the
moving crate pass through the other without an impulse.

In event mode, optional `Config::recover_timed_corners` attempts a single
closest-feature contact only when the selected timed pair is missing from
the regular gather. With separated rectangles, the closest pair includes
a vertex on at least one rectangle, even for parallel edges; projecting
each of the eight vertices onto the other box finds that minimum. The
contact uses the shortest-gap normal and positive separation. The fallback
requires a strictly positive SAT gap and caps Euclidean distance at
0.0001 (twice the sweep skin). It never replaces a clipped manifold or
handles overlap, initial contacts, sweep/budget stops, or the legacy path.
It uses canonical pair order and a feature ID outside the clipped range.

- Elastic diagonal case, both insertion orders: baseline x=0/-1.6;
  recovered x=-2.60002/+1.00002, with momentum transferred to the other
  box. The captured pose, swapped normal, overlap and distant rejection
  also have regressions.
- Compare `--diagnose-contacts` and `--diagnose-corner-recovery`. The
  four-substep forward burst recovers the original selected pair on tick
  3 (missing 1 to 0). That run now leaves 11.145 rather than 10.917
  tick-equivalents unspent. The one-substep burst, pile, and reversed
  four-substep burst never trigger recovery and their measured outcomes
  stayed unchanged. This corrects a reproduced corner pass-through;
  it is not a dense-scene performance fix, so the option remains off
  by default.

## H-030: Recover an approaching corner at time zero

`Config::recover_initial_corners` separately opts into a pre-drift fallback
for already near-touching, separated boxes. It requires the initial contact
pass. It runs only if narrow edge clipping found nothing, uses the same
axis threshold (0.00005) as the sweep's start-contact classification,
retains the 0.0001 Euclidean limit, and requires negative normal velocity
at the contact point, including angular motion. Static masks and pair
order are unchanged. `Step::ccd_initial_corners` is a subset of initial
pairs; it does not spend a timed event or set `first_impact`. Do not
mistake this for recovery of initial penetration or rotational separation
and re-entry within a substep.

- Diagonal corner gap of 0.00004 on both axes: old centers x=0/-1.99996
  (pass-through) versus -3/+1.00004 after the pre-drift response.
- Both insertion orders at 1, 2 and 4 substeps (including sorted gather),
  approaching and separating pairs, a 0.00006-axis later hit, and static
  CCD on/off checked. The later hit deliberately retains H-029 timed
  recovery in both configs.
- Compare `--diagnose-corner-recovery` with `--diagnose-initial-corners`.
  All 416 logged scene rows were identical: the burst and jostled pile
  did not encounter the new start-corner case. This is a targeted
  correctness change, not a dense-scene performance result.

## H-031: Resume a sweep after a certified release

The old sweep returned start-contact and stopped looking even when a
near-touching spinning body first moved away, hit the same body later,
and cleared before the final pose. `Config::retry_released_sweeps` now
opts event mode into retrying under a narrow condition. It requires the
initial contact pass and is off by default.

For a rotating pair with a positive time-zero SAT gap above the existing
margin and inside the sweep skin, try at most twelve decreasing prefix
lengths. A fixed-axis Taylor lower bound on separation is concave, so
positive endpoints certify separation throughout the prefix. Require the
end bound to exceed twice the sweep skin, then resume normal advancement
using the same SAT evaluation budget. A one-evaluation configuration
returns a limited result at the certified prefix. If no prefix is
certified, or the pair starts overlapped, return the original start-contact
classification. This rule does not solve overlap or continuously touching
angular motion; it cannot search through an uncertified release.

- Spinning rectangle vs. wall: old sweep reported only start-contact.
  New sweep returns at fraction 0.717912 (about 11.965 ms), just before
  the analytic overlap at 0.717976, in 32 SAT evaluations. Checked against
  10,001 analytic samples over the certified/retried interval, both argument
  orders and both bound modes. The full world applies an impulse only
  with the option enabled. Mirrored counter-rotating rectangles also
  detect the return. The clear, closing, overlap and work-cap cases are
  separately covered.
- `--diagnose-release` compared with `--diagnose-initial-corners`:
  all 416 logged scene rows match. There is no measured dense-scene gain.
- Fixed a separate H-029 dependency: the selected pair ID was assigned
  only under profiling, even when timed-corner recovery needed it.
  The same pass-through/rebound comparison now covers profiling on and off.

## H-032: Extend certified release to exact touch

H-031 required a strictly positive initial margin. Its existing opt-in
`retry_released_sweeps` now accepts a computed zero start as well. If the
fixed-axis concave lower bound is nonnegative at time zero and strictly
positive at the certified end, every interior point has positive
clearance. The end still has to clear twice the sweep skin. A negative
start is rejected without tolerating penetration; closing or sliding
touches still use the existing time-zero classification when release
cannot be certified. No budget or default changes.

- 24 analytic exact-touch orientations, 48,000 separation samples,
  both sweep argument orders. The representative case stopped only
  at time zero before; it now finds the return at fraction 0.723994
  (12.0666 ms), ahead of analytic overlap at 0.724061, in 33 SAT
  evaluations. The world still processes the initial manifold and
  now responds to the later impact in both insertion orders.
- Tested negative starting gaps, closing rotation, and sliding
  continuously at the wall. All 416 dense diagnostic rows match H-031.
  This is narrow correctness coverage, not a penetration solver or
  a performance change.


### December 29, 2026: adaptive gather is the default

The qualified adaptive-axis policy now ships as the default in the bounded
rotating CPU world, with brute force retained as an explicit reference.
A new default-versus-reference test runs 96 separated vertically aligned
bodies over 120 fixed ticks (four substeps each). The reference visits
2,188,800 pairs; the adaptive path visits zero after interval rejection.
All poses, advancement and contact state match exactly within the build.
This is a sparse-workload pair-visit count, not a timing or universal speedup.
Dense overlap can still be quadratic; the separate moving CCD planner and
GPU support are not changed. The default capacity now uses the existing
96-body bound, with explicit failure diagnostics and configurable smaller
limits. See [rotating contacts](rigid_contacts2d.md).
