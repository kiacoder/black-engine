# Tutorial: Measure a frame-time budget

**Goal:** Understand why a smooth median can coexist with a hitch. This exercise uses synthetic numbers, not Black Engine performance results. Save as `frame_times.py` and run it with Python 3.

```python
from math import ceil
from statistics import median

samples = [7.6, 8.0, 7.9, 8.1, 7.8, 8.2, 8.0, 8.3, 8.5, 24.0]
budget = 1000 / 120
ordered = sorted(samples)
def nearest_rank(values, percentile):
    if not values or not 0 < percentile <= 1:
        raise ValueError("need samples and a percentile in (0, 1]")
    return sorted(values)[ceil(percentile * len(values)) - 1]

over_budget = sum(value > budget for value in samples)
print(f"median={median(samples):.2f} ms")
print(f"p95={nearest_rank(ordered, .95):.2f} ms")
print(f"over budget={over_budget}/{len(samples)}")
assert nearest_rank(ordered, .95) == 24.0
assert over_budget == 2
```

### Interpret the output

The median is 8.05 ms, just inside the 120 Hz frame budget of about 8.33 ms. Yet two frames exceed it, and the 24 ms frame matters. This is a tiny sample; nearest-rank p95 is simply the maximum here. Collect enough frames and report the estimator. Do not mix capture stalls from a diagnostic run into a supposedly normal benchmark.

**Try it:** Replace the 24 ms value with 8.1. Compare both metrics. Next, describe how you'd tell a CPU submission spike from a GPU shading spike; use separate timelines rather than guessing from just FPS.

**Next:** [Capture a GPU frame](Tutorial-GPU-Frame-Capture.md), [validation methodology](Validation-and-Benchmarks.md).
