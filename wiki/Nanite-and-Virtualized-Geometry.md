# Nanite and virtualized geometry

This guide explains Nanite as a complete virtualized-geometry system, then connects its public architecture to Black Engine's independent Black-Mesh implementation. It is a technical learning guide, not a claim of feature parity.

## The short version

Nanite converts source meshes into small clusters and a hierarchy of approximations. At runtime, it selects a view-dependent, non-overlapping frontier, culls invisible work, streams the required data, and renders through a specialized visibility/material pipeline. Automatic LOD is only one part of the system.

## The five systems that must work together

1. **Representation:** clusters, parent approximations, source ancestry, bounds, and error.
2. **Selection:** a valid frontier based on projected screen-space error.
3. **Visibility:** instance/cluster culling, frustum tests, backface tests, and conservative HZB occlusion.
4. **Raster/material:** hardware or compute rasterization, compact visibility identity, then material/attribute resolve.
5. **Residency:** page requests, asynchronous IO/decode/upload, fallback representation, and fence-safe eviction.

A failure in any one system can create holes, popping, excess memory use, or a slower renderer.

## Why hierarchy quality comes first

A meshlet builder designed for conventional rendering is not automatically a good virtual-geometry builder. The hierarchy must produce useful parent approximations, preserve material and attribute boundaries, keep error conservative, and avoid tiny unusable clusters. The public Bevy implementation journal is valuable because it documents real DAG partitioning and rasterization mistakes.

## Screen-space error

For a world-space error e at depth z, a useful first approximation is:

pixel_error ≈ e * viewport_height / (2 * z * tan(vertical_fov / 2))

A real engine also accounts for transforms, conservative bounds, near-plane behavior, and hysteresis. The selected set must cover the visible source exactly once: never select both an ancestor and its descendant.

## Visibility buffer

A visibility pass can write only the winning primitive identity and depth. A later pass reconstructs the material inputs. This avoids evaluating complex materials for hidden fragments, but requires correct barycentric/attribute reconstruction and derivative rules. Transparency and special materials need explicit fallback paths.

## Streaming is part of correctness

Keep a resident root/coarse representation. Track page state from request through IO, decode, upload, fence completion, and residency. Evict only after the final GPU use. If fine detail is missing, render a valid parent instead of leaving a hole.

## Hardware rasterization before software rasterization

Nanite's public architecture uses both hardware and compute software rasterization. The software path can help for tiny triangles, but is difficult to make pixel-exact. Bevy's public implementation experience recommends delaying it until the hierarchy and hardware path are stable. Measure on the target GPU; do not copy thresholds or atomic choices blindly.

## Displacement

Nanite Tessellation demonstrates that displacement can be a compact representation of detail, not just an effect layered on top of geometry. It requires conservative displacement bounds and careful programmable work scheduling. It belongs after the static hierarchy, streaming, and material resolve are reliable.

## Black Engine: current boundary

Black-Mesh already has cluster building, hierarchy/LOD, CPU frontier selection, seam handling, GPU atlas/traversal, culling/HZB, and page-related components. Research 20 records GPU LOD atlas integration with D3D12/Vulkan while CPU selection remains the oracle/fallback. It also explicitly lists production streaming, visibility-buffer/material resolve, general attribute seams, software raster parity, and 10M-scale evidence as open gates.

Do not describe Black-Mesh as Nanite parity. Follow [Black-Mesh Research Trace](Black-Mesh-Research-Trace.md) and [Research 31](../research/31-nanite-deep-research-2026-12-27.md) for the detailed evidence, recommendations, and staged roadmap.

## Read next

- [Research 01 — Geometry virtualization state of the art](../research/01-geometry-virtualization-sota.md)
- [Research 11 — Nanite deep dive](../research/11-nanite-deep.md)
- [Research 20 — Black-Mesh continuous LOD](../research/20-black-mesh-continuous-lod.md)
- [Research 31 — Nanite and Black-Mesh synthesis](../research/31-nanite-deep-research-2026-12-27.md)
- [Geometry and visibility fundamentals](Geometry-and-Visibility.md)
- [Black-Mesh research trace](Black-Mesh-Research-Trace.md)

## Original deep-research report

The full Nanite-specific original investigation is preserved at [Research 32 — Nanite and Virtualized Geometry](../research/32-nanite-virtualized-geometry-original-research-2026-12-27.md). It contains the detailed UE 5.9-era architecture research, cluster/DAG construction, culling, dual rasterization, visibility/material shading, page streaming, compression, shadows, ray-tracing clusters, programmable rasterization, foliage, animation, platform constraints, and Black Engine recommendations. The separate [Research 31 synthesis](../research/31-nanite-deep-research-2026-12-27.md) connects those findings to the existing Black-Mesh engineering records.

## Primary architecture reference

Karis, Stubbe and Wihlidal presented *A Deep Dive into Nanite Virtualized Geometry* in the [2021 SIGGRAPH course](https://advances.realtimerendering.com/s2021/). Use that dated presentation for the original architecture. For Black Engine, inspect the [selection tests](../tests/black_mesh_lod_selection_tests.cpp) before drawing comparisons about hierarchy coverage.
