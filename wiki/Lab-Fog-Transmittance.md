# Lab: prove a fog slab is stable when split into steps

For a homogeneous medium with extinction σ and length d, transmittance is exp(−σd). In this simplified slab the scalar source function S is constant, so the emitted or in-scattered contribution is S(1−T). Represent a segment by its contribution L and transmittance T. Then compose a near segment in front of a far one as (Lnear + Tnear Lfar, Tnear Tfar).

Save the code block as lab.py and run it with Python 3. No packages or GPU are needed.

~~~python
from math import exp, isclose

def slab(extinction, length, source):
    t = exp(-extinction * length)
    return source*(1-t), t

def over(near, far):
    return near[0] + near[1]*far[0], near[1]*far[1]

one = slab(0.4, 5, 0.7)
split = over(slab(0.4, 2, 0.7), slab(0.4, 3, 0.7))
assert all(isclose(a, b) for a, b in zip(one, split))
assert slab(0, 5, 0.7) == (0., 1.)
warm, cool = slab(0.4, 2, 0.9), slab(0.4, 3, 0.2)
assert isclose(over(warm, cool)[1], over(cool, warm)[1])
assert not isclose(over(warm, cool)[0], over(cool, warm)[0])
for label, p in [('one', one), ('split', split), ('warm in front', over(warm, cool))]:
    print(label, f'L={p[0]:.6f}  T={p[1]:.6f}')
~~~

The one-step and split cases should agree to floating-point tolerance. Reordering two different source functions changes light reaching the camera but not the total transmittance in this example. Given a background radiance B, the final result is L + T×B, not L + B.

**Change one variable:** Put an opaque wall at distance 2, so the integral stops there. Compare against accidentally integrating to 5. This exercise assumes scalar linear radiance and does not model changing illumination, phase functions or nonlinear tone mapping.

Read [Atmosphere and volumes](Atmosphere-and-Volumes.md) and [pbrt: Transmittance](https://pbr-book.org/4ed/Volume_Scattering/Transmittance).

**Check the split.** Optical depths add, so two segments with optical depth 1 give total transmittance exp(−2) ≈ 0.135335. If the split changes the result beyond rounding, check whether the far segment’s contribution was attenuated by the near segment.
