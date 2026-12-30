# Lab: draw two triangles without cracks

A rectangle made of two triangles should give every interior sample exactly one owner. A test that accepts equality on both triangles counts pixels on their common diagonal twice; a strict test drops them. Here we give a zero edge value to just one of the two opposite edge directions. This is a teaching convention on a y-down grid, not a hardware conformance test. Vertices are integers and sample positions are doubled so half-pixel centers are exact.

Save the code block as `lab.py`, then run `python lab.py` (or `py -3 lab.py` on Windows). Python 3 and its standard library are enough.

```python
def covers(t, x, y):
    for (ax, ay), (bx, by) in zip(t, t[1:] + t[:1]):
        dx, dy = bx - ax, by - ay
        edge2 = dx * (2*y + 1 - 2*ay) - dy * (2*x + 1 - 2*ax)
        owns_edge = dy < 0 or (dy == 0 and dx > 0)
        if edge2 < 0 or (edge2 == 0 and not owns_edge):
            return False
    return True

a = [(0, 0), (8, 0), (8, 8)]
b = [(0, 0), (8, 8), (0, 8)]
grid = [int(covers(a, x, y)) + int(covers(b, x, y))
        for y in range(8) for x in range(8)]
assert grid == [1] * 64
print('64 samples; each covered exactly once')
```

**Try it:** Replace the tie rule with unconditional acceptance and count the diagonal samples drawn twice. Then reverse a triangle's winding: its edge signs reverse too, so normalize vertex order before rasterizing if you want to accept either winding. More to read: [Coordinate spaces](Coordinate-Spaces.md) and [Direct3D rasterization rules](https://learn.microsoft.com/en-us/windows/win32/direct3d11/d3d10-graphics-programming-guide-rasterizer-stage-rules).

**Expected failure counts.** The shared diagonal passes through eight sample centers. Accepting equality on both triangles produces eight double hits. Rejecting it on both produces eight holes. Count zero and double coverage separately because their errors can cancel in a total.
