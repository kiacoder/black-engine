# Geometry virtualization, simplification and visibility

**Reference article.** Virtualized geometry divides preprocessed meshes into independently selectable and streamable regions. A usable implementation needs more than a triangle reducer: build hierarchical representations, bound approximation error, select an addressable set, manage memory residency, and handle missing pages without holes.

## Simplification and error
A plane has normalized coefficients p = (nx, ny, nz, d). Its squared distance at homogeneous position v is v^T (p p^T) v. Summing these quadrics allows a candidate contraction to be scored using contributions from both endpoints. Singular minimization needs a fallback such as endpoints or a midpoint. Geometry-only error misses hard edges, UV seams, thin surfaces and material boundaries; preserve or weight those attributes explicitly. Algorithmic error estimates do not prove a conservative bound.

A useful projected size estimate for a feature at positive view depth z is approximately e * H / (2*z*tan(fov_y/2)), where e is a world-space error and H is viewport height. Account for object scaling and use a conservative near depth for bounds; near-camera geometry needs explicit handling. Select a hierarchy frontier so parent and children do not both submit implicitly. LOD hysteresis can reduce rapid switching but must not hide missing parent coverage.

## Visibility and residency
First reject out-of-frustum bounds. Backface-cone culling is valid only when cone orientation and instance transforms support it. An HZB stores a conservative depth extremum over regions; the correct reduction and comparison depend on the depth convention. A previous-frame HZB needs camera-cut, resize and moving-occluder invalidation or a fail-open policy.

Keep request generation, disk read, upload scheduling and fence-complete residency as distinct stages. Budget reserved bytes separately from logical payload; evict only after last GPU use. Missing details should land on a resident fallback, not an invisible region.

## Practical experiment
Build a welded cube, a thin double-sided sheet and a row of instances crossing an LOD boundary. Freeze visibility, vary only LOD, then freeze LOD and vary only occlusion. Log unique asset triangles, effective source triangles, submitted triangles, draws, page faults and rendered image error. A million instanced input triangles is not a million unique or rasterized triangles.

**Sources:** [Garland and Heckbert, QEM, SIGGRAPH 1997](https://www.cs.cmu.edu/~garland/quadrics/), [Karis et al., Nanite, SIGGRAPH 2021](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf), [Black-Mesh evidence and scope](../research/BLACK_MESH_FINDINGS.md).

Trace project notes against source in the [Black-Mesh research guide](Black-Mesh-Research-Trace.md).

## Nanite and virtualized geometry

For the full pipeline—cluster hierarchy, projected-error frontier selection, culling, visibility buffers, material resolve, paging, displacement, and the Black-Mesh transfer plan—see [Nanite and virtualized geometry](Nanite-and-Virtualized-Geometry.md) and [Research 31](../research/31-nanite-deep-research-2026-12-27.md).
