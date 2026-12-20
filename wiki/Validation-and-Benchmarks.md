# Renderer validation and reproducible benchmarks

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
