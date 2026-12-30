# Lab: stop transparent texels from tinting your mipmaps

A straight-alpha texel stores RGB independently of coverage. A fully transparent blue texel should contribute no blue when averaged with opaque red. Averaging the stored RGB channels separately from alpha fails that test. Use linear-light, premultiplied inputs for the reduction, then unpremultiply only if the resulting storage or consumer expects straight alpha.

Save the code block as lab.py and run it with Python 3. No packages or GPU are needed.

~~~python
from math import isclose

def reduce_straight(tile):
    alpha = sum(a for _, _, _, a in tile) / len(tile)
    premul = tuple(sum(p[c]*p[3] for p in tile)/len(tile)
                   for c in range(3))
    return premul, alpha

tile = [(1., 0., 0., 1.), (0., 0., 1., 0.),
        (0., 0., 1., 0.), (0., 0., 1., 0.)]
rgb_p, alpha = reduce_straight(tile)
over_green = (rgb_p[0], rgb_p[1] + (1-alpha), rgb_p[2])
assert rgb_p == (0.25, 0., 0.) and alpha == 0.25
assert over_green == (0.25, 0.75, 0.)
assert reduce_straight([(0.2,0.3,1.,0.)]*4) == ((0.,0.,0.),0.)
assert isclose(rgb_p[0]/alpha, 1.)
print('premultiplied mip:', rgb_p, 'alpha:', alpha)
print('over a green background:', over_green)
~~~

Naively averaged straight RGB would be (0.25, 0, 0.75). Multiplying it by the averaged alpha afterward lets transparent blue leak into the final edge. Do not copy this reduction directly to metallic/roughness or tangent-space normal data, and do not assume it preserves coverage for alpha-tested foliage. Alpha masking may need a separate coverage-preserving policy.

**Change one variable:** Make a blue texel 50% opaque and predict the new blue contribution and alpha. Inspect the mip value and then the composite; confusing these two views can lead to chasing the wrong bug.

Read [Textures and sampling](Textures-and-Sampling.md), [linear-light blending](Tutorial-Linear-Light.md), and [W3C compositing: simple alpha compositing](https://www.w3.org/TR/compositing-1/#simplealphacompositing).

**Check the variation.** With one blue texel at half opacity, the premultiplied average is (0.25, 0, 0.125) and alpha is 0.375. Over opaque green the linear RGB result is (0.25, 0.625, 0.125).
