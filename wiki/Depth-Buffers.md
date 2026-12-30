# Depth buffers and precision

A depth test compares the incoming sample's depth against stored depth. The comparison and update are separate decisions: a material can test depth without writing it, as is common for conventional sorted translucent rendering. Picking, shadows, fog, and screen-space reconstruction all need the correct depth convention for the texture they consume.

## Derive the mapping before changing it

For positive camera distance z, near n, far f, and a conventional zero-to-one projection, d = f/(f−n) − fn/((f−n)z). At z=n this gives 0; at z=f it gives 1. Reversed depth uses 1−d; with an infinite far plane it becomes n/z. A floating-point format's denser spacing near zero then helps compensate for perspective's nonlinear distribution.

| Convention | Clear | Common comparison | Nearest value |
|---|---:|---|---:|
| Conventional, 0 to 1 | 1 | less or less-equal | 0 |
| Reversed, 0 to 1 | 0 | greater or greater-equal | 1 |

Integer depth has uniform quantization in stored depth; flipping the mapping alone does not yield the floating-point benefit. For a full position reconstruction, undo the viewport mapping, then apply the matching inverse projection and divide by the reconstructed homogeneous w. Test at known depths and screen positions. Compare view-space distances rather than raw stored values if you want a tolerance expressed in meters.

## Diagnose the visible problem

- **Z-fighting:** Start with coincident geometry and near-plane selection. Test two nearly coplanar surfaces at multiple distances.
- **Everything disappears after switching conventions:** Compare depth clear and compare op against the projection's endpoints; audit any depth prepass.
- **Occlusion culling hides visible objects:** Verify the hierarchy's conservative reduction and object test together. For a farthest-depth bound, use maximum with conventional depth and minimum with reversed depth, accounting for uncovered samples and the actual depth test.
- **Shadows change unexpectedly:** Shadow maps can use a separate convention. Check bias direction, sampler comparisons, and projection independently.

Run the [precision lab](Lab-Depth-Precision.md), then read [NVIDIA’s depth-precision analysis](https://developer.nvidia.com/blog/visualizing-depth-precision/).

## A numerical check

For near 0.1 and far 100, a point at view distance 1 maps to approximately 0.900901 with conventional zero-to-one depth and 0.099099 with reversed depth. A stored value near 0.9 is therefore compatible with a point only one unit away. Use the same projection when reconstructing the distance.
