# Image formation and rasterization

**Reference article.** A raster renderer converts primitives into samples, evaluates visible surfaces, and turns the result into a display signal. Rasterization answers a coverage question; shading answers a light transport question. Neither implies the other.

## From object to pixel
1. Transform position from object to world, view, and homogeneous clip space. Clip before dividing by w; points behind the eye can otherwise produce unbounded screen coordinates.
2. Apply perspective division, then the viewport transform. Declare the API's clip-depth range and viewport orientation rather than assuming them. One-sided geometry needs a consistent handedness and winding convention, including mirrored instances.
3. Compute coverage at defined sample positions. A shared-edge fill rule should avoid double-coverage or cracks. A covered sample can still fail depth, stencil, or later shader tests.
4. Interpolate perspective-dependent attributes. For screen-space barycentrics b_i and clip-space w_i, interpolate attribute a by sum(b_i*a_i/w_i) / sum(b_i/w_i). Ordinary screen-linear interpolation is appropriate only for attributes explicitly declared that way.
5. Blend/composite linear values with the right alpha convention. Output encoding comes after the linear operations that need it.

## Diagnostic signatures

| Symptom | First place to check | Decisive fixture |
|---|---|---|
| A checkerboard swims on an angled quad | Perspective-correct interpolation | Two triangles forming a receding grid |
| Mirrored object disappears | Determinant sign, winding, back-face culling | Original and negative-X scale side by side |
| Depth fighting at distance | Near plane, depth format and projection | Two planes with known separation at increasing range |
| One-pixel seam on shared diagonal | Fill rule, edge precision, sample positions | Adjacent triangles with contrasting flat colors |

Reversed-Z is a coordinated choice: projection, clear value, comparison, and every depth consumer must agree. Perspective depth is not a linear distance buffer. Reconstruct position with the actual projection and viewport conventions or store view depth explicitly. Design the first render captures to expose depth, coverage and intermediate shading rather than only the final screenshot.

**Related:** [GPU architecture](GPU-Architecture.md) · [Color](Color-and-HDR.md) · [Validation](Validation-and-Benchmarks.md)

**Sources:** [Vulkan rasterization chapter](https://docs.vulkan.org/spec/latest/chapters/primsrast.html), [WebGPU specification](https://www.w3.org/TR/2026/CRD-webgpu-20261116/), [PBRT 4e](https://pbr-book.org/4ed/contents).

## Next steps

Continue with [Coordinate spaces](Coordinate-Spaces.md), [Depth buffers](Depth-Buffers.md), and the [shared-edge lab](Lab-Shared-Edge-Rasterizer.md).

## Isolate a wrong pixel

Hold the camera fixed. Check coverage first, then depth, interpolated UVs, the material sample, linear lighting and display encoding. The [shared-edge](Lab-Shared-Edge-Rasterizer.md), [perspective](Lab-Perspective-Correct-UVs.md) and [linear-light](Tutorial-Linear-Light.md) exercises isolate three of those steps with numeric checks.
