# Coordinate spaces and projection

A renderer moves points through a chain of coordinate systems. Before debugging a matrix, write down the input space, output space, multiplication order, handedness, and units. A correct matrix used at the wrong boundary is still a bug.

| Space | What a coordinate means | Typical operation |
|---|---|---|
| Object | Position relative to a mesh's origin | Model transform |
| World | Shared scene coordinates, often meters | Camera view transform |
| View | Position relative to the camera | Projection |
| Clip | Homogeneous coordinates (x, y, z, w) | Clip primitives before division |
| NDC | Clip coordinates divided by w | Viewport transform |
| Framebuffer | Pixel-space position and depth | Sample coverage, depth test |

## Why there is a fourth number

For column vectors, clip = P × V × M × (x,y,z,1). A direction has w=0 before affine transformation, so translation does not move it. Projection is not affine: it generally creates a position-dependent w. For example points with the same clip x and w of 2 versus 4 have NDC x of x/2 versus x/4. Matrix storage order alone does not determine multiplication convention. Verify a known point before transposing anything.

In WebGPU, x and y span −1 to +1 in NDC and z spans 0 to 1. Do not copy a projection built for another backend without checking its clip-depth convention and viewport Y orientation. Clip a triangle that crosses the near plane before the perspective divide; an endpoint with w near zero cannot be handled by clamping its projected 2D coordinate.

## Perspective-correct interpolation

Given screen barycentrics λ and per-vertex values a and w, compute a = Σ(λᵢ aᵢ/wᵢ) / Σ(λᵢ/wᵢ). At the screen midpoint of an edge with a=(0,1) and w=(1,2), the value is 1/3, not 1/2. For normals under a nonuniform scale, transform the normal with the inverse transpose of the linear transform and normalize it. This keeps it perpendicular to transformed tangent directions.

**Debug loop:** Draw one point on each camera axis. Next, render a near-plane crossing and a rotated checkerboard. A sign mismatch usually appears in the axes test; wrong UV interpolation appears on the checkerboard. Continue with [Depth buffers](Depth-Buffers.md) and [Shared-edge rasterizer](Lab-Shared-Edge-Rasterizer.md).

Primary source: [WebGPU coordinate systems](https://www.w3.org/TR/webgpu/#coordinate-systems).

Test the midpoint yourself with the [perspective-correct UV lab](Lab-Perspective-Correct-UVs.md).

## Native interchange lessons and reusable qualification (2026-12-22)

Static world transforms and skinned bind-space must not be conflated. glTF column-vector jointWorld * inverseBind equals row-vector inverseBind * jointWorld. FBX geometryWorld is distinct from bone node world; independent exporter position oracle catches double-transform errors.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)
