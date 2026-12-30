# Lab: draw a line between valid history and a ghost

A temporal blend can hide noise, but only when history belongs to the same surface. This deliberately tiny model uses one row of samples. Motion tells us where to look in the prior row; previous depth is compared against the expected previous depth of the current surface. Invalid history returns the current sample without blending.

Save the code block as lab.py and run it with Python 3. No packages or GPU are needed.

~~~python
from math import isclose

old_color = (0.1, 0.9, 0.2)
old_depth = (9., 2., 9.)

def resolve(now, x, motion, expected_previous_depth, reset=False):
    old_x = x + motion
    if reset or not 0 <= old_x < len(old_color):
        return now
    if abs(old_depth[old_x] - expected_previous_depth) > 0.1:
        return now
    return 0.2*now + 0.8*old_color[old_x]

valid = resolve(0.8, 2, -1, 2.)
new_reveal = resolve(0.2, 1, 0, 9.)
assert isclose(valid, 0.88)
assert new_reveal == 0.2
assert resolve(0.4, 0, -1, 9.) == 0.4
assert resolve(0.8, 2, -1, 2., reset=True) == 0.8
print('valid history:', round(valid, 2), 'newly revealed:', new_reveal)
~~~

With a fixed history weight and no depth test, the newly revealed surface would blend toward the previous foreground and leave a visible ghost. The teaching tolerance is 0.1 in the toy's depth units; real temporal methods use a depth convention, a compatible reprojection, and decisions around discontinuities and jitter.

**Change one variable:** Flip the motion-vector sign. Note that a failed motion lookup and genuinely invalid history can both show the current color even though they have different causes. Add a diagnostic acceptance flag before choosing blend weights.

Read [Temporal debugging](Temporal-Debugging-Playbook.md), [Black Engine's native temporal fixture](Temporal-Resolve-Evidence.md), and [AMD's temporal reconstruction reference](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/super-resolution-temporal/).

**Scope of the toy model.** Motion here is an integer offset in samples. A fractional offset needs a sampling rule and a validity check for each contributing tap. The [native resolve shader](../engine/shaders/black_horizon_temporal_resolve.frag) provides a separate implementation to inspect.
