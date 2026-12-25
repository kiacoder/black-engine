# Renderer validation and reproducible benchmarks

## December 2026 audit lesson

The audit corrected the ineffective unique-geometry interpretation: 32,768 shared triangles × 320 instances is effective geometry, not 10 million unique triangles. The controlled Black-Lab seven-plane lineage, independent CPU oracle and 18 native phases demonstrate scoped correctness, not generalized performance. [Retrospective](../docs/BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md).

**Reference article.** Treat a renderer test as an experiment: declare what changes, what stays fixed, what observation would falsify the hypothesis, and how the failure will be recorded. A build passing, a correct image, a fast pass, and a playable frame are four different evidence claims.

## Evidence ladder

| Level | What it establishes | What it does not |
|---|---|---|
| Analytic oracle | Invariant in a defined model or fixture | Driver/compiler behavior |
| CPU implementation test | Determinism or correctness for specific inputs | Native GPU output |
| Native capture | Render result under recorded configuration | General performance or portability |
| Matched A/B | Bounded quality/cost difference under stated settings | Unmeasured devices, user scenes, or quality parity |
| Holdout and repeat | Selected robustness beyond the tuned fixture | Universal correctness or production readiness |

Log commit, local diff identifier if any, binary and inputs hashes, backend/adapter/driver, resolution, camera trace, random seed, shader flags, warm-up, sample count and methodology. Separate debug readback from timing runs. Use sample distributions (median and tails such as p95/p99), not only average. Quantile estimators differ for short runs; declare the convention.

CPU wall-clock, GPU timestamp intervals and displayed frame cadence answer different questions. Sums of selected GPU pass times can overcount overlapping work or omit important waits. At 120 FPS the displayed frame budget is about 8.33 ms. A sum of render passes below that value is not proof of sustained 120 FPS.

For a worked graphics A/B and a physics holdout, see [Shared sky playbook](Shared-Sky-Playbook.md) and [Physics experiments](Physics-Experiments.md).

## Investigation playbook
Reproduce on an immutable reference. For image differences, retain a mask and at least one matched control. Compare scene-linear buffers before display transforms, then inspect temporal sequences. Isolate causes in the cheapest reliable order: geometry, visibility, direct light, indirect light, display. A numerical mask is a symptom, not automatically a root cause. Freeze acceptance thresholds before fixes; any changed test definition needs an explicit rationale and old/new results.

**Sources:** [NVIDIA Nsight GPU Trace reference](https://docs.nvidia.com/nsight-graphics/UserGuide/gpu-trace-overview.html), [Black Engine acceptance fixture design](../research/27-acceptance-and-documentation-design-2026-12-01.md), [Renderer Foundations v4 experiment](../docs/BLACK_ENGINE_RENDERER_FOUNDATIONS_V4.md).

## Native interchange lessons and reusable qualification (2026-12-22)

Batch 10 final 58/58 fresh package, 18/18 native, 33/33 portable CPU each OS and both hosted workflows; independent fixture licensing and bit/position/pixel comparisons. Avoid summing overlapping regression suites as unique tests.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)
