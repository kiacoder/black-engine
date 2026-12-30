# Lab: estimate the same integral with less noise

The area under x² on [0,1] is 1/3. Uniform samples estimate it by averaging x². Instead, choose a density p(x)=2x: if U is uniform then sqrt(U) has this density. Each contribution must be divided by p, so the estimate averages x/2. This simple example isolates the weighting before you try it on rays.

Save the code block as `lab.py`, then run `python lab.py` (or `py -3 lab.py` on Windows). Python 3 and its standard library are enough.

```python
from math import sqrt
from random import Random
from statistics import mean, pvariance

rng = Random(23)
u = [rng.random() for _ in range(25000)]
uniform = [x*x for x in u]
importance = [sqrt(x)/2 for x in u]
for values in (uniform, importance):
    assert abs(mean(values) - 1/3) < 0.01
assert pvariance(importance) < pvariance(uniform) / 4
for name, values in [('uniform', uniform), ('importance', importance)]:
    print(name, f'estimate={mean(values):.6f}',
          f'empirical variance (divisor N)={pvariance(values):.6f}')
```

**Try it:** Remove the division by the density. The estimate now approaches 1/2, not 1/3. More samples cannot correct this bias. Variance here is the variance of individual contributions, not the variance of the mean: for independent samples, divide it by sample count to estimate the latter. See [Monte Carlo light transport](Monte-Carlo-Light-Transport.md) and [pbrt: Improving Efficiency](https://pbr-book.org/4ed/Monte_Carlo_Integration/Improving_Efficiency).

**Analytic check.** The uniform contribution has variance 1/5 − 1/9 = 4/45. The importance contribution has variance 1/8 − 1/9 = 1/72. Their ratio is 5/32. The two estimators reuse the same uniform draws, so their outputs are correlated even though draws within each sequence are independent.
