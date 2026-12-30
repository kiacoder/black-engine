# Lab: why a checkerboard swims on a tilted surface

A straight line in screen space does not generally represent equal steps along a tilted polygon in 3D. A rasterizer first computes screen-space interpolation weights. To interpolate a vertex attribute such as U, weight each vertex by reciprocal clip-space w, then divide by the weighted sum of reciprocal w. This lab uses a single edge so you can test the effect without a 3D renderer.

Save the code block as lab.py and run it with Python 3. No packages or GPU are needed.

~~~python
from math import isclose

def affine(t, a, b):
    return (1-t)*a + t*b

def perspective(t, a, b, wa, wb):
    numerator = affine(t, a/wa, b/wb)
    denominator = affine(t, 1/wa, 1/wb)
    return numerator / denominator

assert isclose(perspective(0.5, 0, 1, 1, 2), 1/3)
assert isclose(perspective(0.5, 0, 1, 2, 2), 0.5)
assert perspective(0, 0, 1, 1, 2) == 0
assert perspective(1, 0, 1, 1, 2) == 1

for i in range(5):
    t = i/4
    print(f'screen={t:.2f}  affine={affine(t, 0, 1):.3f}'
          f'  perspective={perspective(t, 0, 1, 1, 2):.3f}')
~~~

At the screen midpoint, affine interpolation gives 0.500 while the perspective-correct result is 0.333. With equal clip w, both methods agree. For a triangle, replace the two edge weights with three screen-space barycentric weights.

**Change one variable:** Swap the two w values and predict the new midpoint before running. The expected result is 2/3. Treat this as a test for UVs or similar varyings, not a recipe to re-interpolate already normalized device depth using the same formula. The toy assumes finite, positive w and an already-clipped edge.

Read [Coordinate spaces](Coordinate-Spaces.md), then [WGSL interpolation modes](https://www.w3.org/TR/WGSL/#interpolation).

**Midpoint calculation.** The weighted numerator is 0.5 × 0/1 + 0.5 × 1/2 = 0.25. The denominator is 0.5/1 + 0.5/2 = 0.75. Dividing gives 1/3.
