# Lab: measure conventional and reversed depth

Compare the distance represented by one adjacent IEEE binary32 depth value in an ideal infinite-far projection. The input is positive view distance, not a signed view-space Z coordinate. This models storage quantization only: projection arithmetic, actual depth formats, and hardware behavior are outside the experiment.

Save the code block as `lab.py`, then run `python lab.py` (or `py -3 lab.py` on Windows). Python 3 and its standard library are enough.

```python
from struct import pack, unpack

near = 0.1

def next_f32(x):
    bits = unpack('<I', pack('<f', x))[0]
    return unpack('<f', pack('<I', bits + 1))[0]

def f32(x):
    return unpack('<f', pack('<f', x))[0]

def conventional_step(z):
    d = f32(1 - near/z)
    hi = next_f32(d)
    if hi >= 1.0:
        return float("inf")  # No finite farther neighbor.
    return near/(1-hi) - near/(1-d)

def reversed_step(z):
    d = f32(near/z)
    hi = next_f32(d)
    return near/d - near/hi

for z in (1, 10, 100, 1000):
    a, b = conventional_step(z), reversed_step(z)
    assert a > b > 0
    print(f'{z:4}: conventional {a:.8f}, reversed {b:.8f}')
```

**Try it:** Move the near plane closer and see how conventional depth behaves far from the camera. Avoid increasing distance until conventional depth rounds to 1 without handling that endpoint: there is no finite inverse there. To swap a real renderer, audit clears, compare operators, hierarchical depth, shadows, and depth reconstruction. See [Depth buffers](Depth-Buffers.md) and [NVIDIA’s depth-precision analysis](https://developer.nvidia.com/blog/visualizing-depth-precision/).

**Direction matters.** The next larger stored value moves farther in conventional depth and closer in reversed depth. This lab compares the sizes of those local steps. For a strict comparison toward the far plane, step to the next smaller positive stored value in the reversed case. A conventional result of infinity means the adjacent endpoint has no finite inverse.
