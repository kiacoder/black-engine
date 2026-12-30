# Workshop capstone: build a fog-wall reference image

The scene is small enough to reason about without a graphics API: a warm rectangular wall in front of a cool background. Every ray stops at its first opaque surface, so it travels through less fog where the wall is visible. The renderer works in linear RGB until it writes the image.

## Build and compare

1. Save the program in its own folder as capstone.py and run it with Python 3.
2. Keep the two PPM images. They are simple binary pixel maps. Open them in an editor that supports PPM or use the printed sample values.
3. Check one wall pixel and one background-only pixel in both variants before using the screenshot to judge the result.

~~~python
from math import exp, isclose
from pathlib import Path

W, H = 96, 64
WALL, BACK = (0.8, 0.19, 0.06), (0.08, 0.22, 0.65)
FOG = (0.15, 0.20, 0.26)

def ray(x, y, overextend=False):
    wall_visible = 28 <= x < 68 and 18 <= y < 46
    surface, depth = (WALL, 2.) if wall_visible else (BACK, 8.)
    t = exp(-0.2 * (8. if overextend else depth))
    return tuple(s*t + f*(1-t) for s, f in zip(surface, FOG))

def encode(x):
    y = 12.92*x if x <= 0.0031308 else 1.055*x**(1/2.4)-0.055
    return round(255*max(0., min(1., y)))

def image(overextend):
    header = f'P6\n{W} {H}\n255\n'.encode('ascii')
    pixels = bytes(encode(channel) for y in range(H) for x in range(W)
                   for channel in ray(x, y, overextend))
    assert len(pixels) == W*H*3
    return header + pixels

assert isclose(ray(48, 32)[0], 0.15 + 0.65 * exp(-0.4))
assert ray(0, 0) == ray(0, 0, True)
assert ray(48, 32)[0] > ray(48, 32, True)[0]
assert image(False) != image(True)
changed = {(x, y) for y in range(H) for x in range(W)
           if ray(x, y) != ray(x, y, True)}
assert changed == {(x, y) for y in range(18, 46) for x in range(28, 68)}
assert len(changed) == 1120
assert encode(0.) == 0 and encode(1.) == 255 and encode(0.5) == 188

Path('fog-depth-correct.ppm').write_bytes(image(False))
Path('fog-past-wall-bug.ppm').write_bytes(image(True))
print('wall red, correct vs bug:', *[round(ray(48, 32, b)[0], 6)
                                    for b in (False, True)])
~~~

## Explain what the test proves

The deliberately broken fog pass evaluates past the wall without changing which surface was hit. The wall loses contrast, while the background stays identical. This isolates depth-aware composition. The rectangle is a per-pixel coverage mask rather than a triangle mesh, and projection, physically varying illumination, scattering direction and temporal filtering are outside this model.

**Extend it:** Import the [shared-edge lab](Lab-Shared-Edge-Rasterizer.md)’s coverage rule and make the rectangle from two triangles. Assert that no pixel has two owners. Next, move the wall over three frames and use the [history-rejection lab](Lab-History-Rejection.md) to compare a clean reveal with a stale history ghost. Report your chosen fixtures and limitations using the [research record template](Research-Record-Template.md).

Back to the [graphics workshop](Graphics-Workshop.md).
