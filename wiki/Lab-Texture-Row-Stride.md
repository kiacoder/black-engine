# Lab: decode a pixel buffer with padded rows

An image buffer can have unused bytes after each row. This synthetic 3×2 image has 12 useful bytes per RGBA row but uses a 16-byte stride. The padding contains a conspicuous marker. No image library or GPU is necessary.

Save the code block as `lab.py`, then run `python lab.py` (or `py -3 lab.py` on Windows). Python 3 and its standard library are enough.

```python
image = bytes([
    255,0,0,255, 0,255,0,255, 0,0,255,255, 17,17,17,17,
    0,255,255,255, 255,0,255,255, 255,255,0,255, 17,17,17,17,
])

def pixel(x, y, stride):
    assert 0 <= x < 3 and 0 <= y < 2
    i = y * stride + x * 4
    return tuple(image[i:i+4])

assert pixel(0, 1, 16) == (0, 255, 255, 255)
assert pixel(2, 1, 16) == (255, 255, 0, 255)
assert pixel(0, 1, 12) == (17, 17, 17, 17)
print('Correct stride reveals cyan; tight packing reads padding instead.')
```

**Try it:** Change the layout to BGRA and recover the same colors by swizzling the first and third channels. GPU copy alignment is API- and operation-specific: 16 is only this exercise's example. See [Memory layout for graphics](Memory-Layout-for-Graphics.md) and [WebGPU image data layouts](https://www.w3.org/TR/webgpu/#dictdef-gputexelcopybufferlayout).

**Offset check.** The first byte of pixel (2, 1) is at 1 × 16 + 2 × 4 = 24. A tightly packed interpretation instead reads offset 20, which belongs to pixel (1, 1).
