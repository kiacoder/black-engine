# Tutorial: Write a triangle rasterizer

**Goal:** Draw your own picture straight into memory, without a graphics library. Save the program as `triangle.py` and run `python triangle.py` in a scratch directory. It creates one `triangle.ppm` file and refuses to overwrite an existing one.

```python
from pathlib import Path

width, height = 96, 64
background = (13, 19, 30)
vertices = ((12, 10), (82, 16), (39, 55))

def edge(a, b, p):
    return (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])

a, b, c = vertices
area = edge(a, b, c)
assert area > 0
pixels = bytearray()
covered = 0

for y in range(height):
    for x in range(width):
        p = (x + .5, y + .5)
        weights = (edge(b, c, p), edge(c, a, p), edge(a, b, p))
        if min(weights) >= 0:
            rgb = tuple(round(v * 255 / area) for v in weights)
            covered += 1
        else:
            rgb = background
        pixels.extend(rgb)

assert len(pixels) == width * height * 3 and covered > 1000
assert pixels[:3] == bytes(background)
header = f"P6\n{width} {height}\n255\n".encode("ascii")
with Path("triangle.ppm").open("xb") as out:
    out.write(header)
    out.write(pixels)
print("Covered pixels:", covered)
```

### Read the result

Open the PPM in an image viewer that supports Netpbm. You should see a colored triangle on a dark background. Each sample has three edge-function values; after division by signed area, they form barycentric weights. Interior weights sum to one up to numerical precision and can interpolate vertex colors. We intentionally handle only one winding and one triangle. A real triangle pair needs a consistent shared-edge tie-breaking rule; the simple non-strict comparison can count the same edge twice.

**Try it:** Move one vertex and make sure `area > 0` still holds. Then invert two vertices and explain why the assertion should fail. Next, add a second triangle with a shared edge and count exact edge hits before choosing a rule.

**Next:** [Image formation](Image-Formation.md), including perspective-correct interpolation, clipping and depth.

**Reference output.** The supplied 96 × 64 fixture covers 1,500 pixel centers. Its RGB payload has 18,432 bytes before the PPM header. Coverage is a discrete count. Do not expect it always to equal the triangle’s continuous area.
