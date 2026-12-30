# Lab: reproduce and fix a virtual texture seam

In this 1D example, two adjacent virtual tiles are separated in physical memory. The physical texel after the first tile belongs to an unrelated image. Naive linear filtering crosses into that unrelated data. Right-hand padding containing the next virtual neighbor restores the correct result for this footprint.

Save this as lab.py and run it with Python 3. No GPU or packages are needed.

~~~python
def lerp(a, b, t):
    return a * (1 - t) + b * t

def sample(atlas, first, t):
    return lerp(atlas[first], atlas[first + 1], t)

# The last texel of tile A is 30. The first texel of tile B is 40.
without_padding = [10, 20, 30, 250, 40, 50, 60]
with_padding = [10, 20, 30, 40, 250, 40, 50, 60]
expect = lerp(30, 40, 0.5)
wrong = sample(without_padding, 2, 0.5)
right = sample(with_padding, 2, 0.5)
assert wrong == 140.0 and right == expect == 35.0
assert all(sample(with_padding, 2, i / 16) == lerp(30, 40, i / 16)
           for i in range(17))
print(f'Naive atlas: {wrong}; padded atlas: {right}')
~~~

**Try it:** Update tile B's first real texel to 80 without updating the padding. Predict where the seam reappears. Then update the border as part of the same logical residency operation. In 2D and 3D, corners matter too; trilinear filtering additionally samples two mip levels. This example tests a single direction and does not model all the work of a virtual texture.

Read [Virtual textures](Virtual-Texturing-Research-Guide.md) and try the [padded row-stride lab](Lab-Texture-Row-Stride.md) to compare logical tiles with physical buffer rows.

**Expected stale-border result.** With 80 replacing 40, the correct halfway value is 55. The old guard still yields 35, an absolute error of 20. This case catches a stale copy even when the tile mapping itself is correct.
