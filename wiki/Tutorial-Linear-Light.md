# Tutorial: Blend pixels in linear light

**Goal:** See why averaging encoded RGB values gives a different result from mixing linear light. Save and run this as `linear_blend.py`. No images or external packages are required.

```python
def decode_srgb(x):
    return x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4

def encode_srgb(x):
    return 12.92 * x if x <= 0.0031308 else 1.055 * x ** (1 / 2.4) - 0.055

wrong = round(255 * ((0 + 1) / 2))
right = round(255 * encode_srgb((decode_srgb(0) + decode_srgb(1)) / 2))
print(f"encoded averaging: {wrong}; linear-light averaging: {right}")
assert wrong == 128 and right == 188
```

### Why it happens

sRGB encoding intentionally does not store linear light. The value 0.5 in the encoded representation corresponds to about 0.214 in normalized linear light. A 50% coverage average between black and white in linear light is 0.5 before encoding and about 0.735 afterward. That is why the second encoded 8-bit result is 188, not 128.

These functions are for normalized sRGB channels in this exercise; they are not an HDR-output transform or a complete transparency pipeline. Alpha is a separate quantity. Use the same alpha convention throughout a pipeline, and do not apply the RGB transfer function to opacity.

**Try it:** Replace black and white with 0.2 and 0.8. Predict which result is brighter and verify it. Then compare a data texture such as roughness: explain why it should not be automatically treated as an sRGB color.

**Next:** [Color and HDR](Color-and-HDR.md), [materials](Materials-and-Lighting.md).

**Source:** [W3C CSS Color 4 transfer-function reference](https://www.w3.org/TR/2026/CRD-css-color-4-20261207/).

**Check the variation.** For encoded inputs 0.2 and 0.8 the direct midpoint is 0.5. Decoding, averaging and re-encoding produces approximately 0.600, or 153 in 8-bit sRGB.
