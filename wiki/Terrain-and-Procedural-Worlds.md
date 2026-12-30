# Terrain, procedural worlds and stable detail

## Dated Black-Mesh validation - 30 December 2026

[Terrain/foliage evidence](../research/BLACK_MESH_FINDINGS.md) and [GPU handoff](../docs/GPU_QUALIFICATION_HANDOFF_2026-12-30.md) document published synthetic fixtures and a shadow-enabled five-camera historical replay on an unpublished candidate. Ordinary/clustered parity was exact in both APIs; all cross-API thresholds passed. Do not infer native streamed or alpha-clustered PBR conformance.

**Reference article.** Procedural generation creates or places content from rules and inputs; it need not be random or GPU-generated. Define separable layers: terrain shape, material weights, water, vegetation distribution, gameplay navigation and visual placement. Persist the seed, generator version, parameter units and chunk identity. Changing a generator without versioning can alter every authored scene.

## Representations
Height fields are compact and convenient for terrain traversal, but one height per horizontal coordinate cannot represent caves or overhangs. Triangle meshes support arbitrary surfaces and custom topology; they incur preprocessing and memory costs. Signed-distance/voxel approaches support volumetric sculpting at the cost of surface extraction, sampling error and storage. Choose separately for render and collision if appropriate, then validate the difference.

Nested terrain grids or clipmaps surround the viewer with finer samples nearby and coarser rings farther out. Level boundaries need stitching or morphing; a detail map cannot hide geometry cracks. Stable per-chunk sampling should produce the same border vertices and texture inputs regardless of generation order. Use world-space shared randomness or deterministic ownership for border vegetation.

Distinguish silhouette detail from surface detail. A rocky ridge that changes the silhouette needs geometry or an appropriate displacement representation; tiny scratches, weave and pores belong in texture maps with correct UVs and tangent space. During flythroughs track both camera-target distance and projected error. On high-detail edges, atlasing and mipmaps can introduce temporal pop independent of geometry LOD.

**Test grid:** two adjacent chunks generated in opposite orders, a path crossing LOD and chunk edges, a lake/shore line, and a distant pullback. Check border samples, topology, collision agreement, frozen-seed repeatability, and shadow contact in motion. Report geometry/VRAM data separately from aesthetic judgments.

**Sources:** [Losasso and Hoppe, Geometry Clipmaps](https://hhoppe.com/proj/geomclipmap/), [SIGGRAPH 2021 terrain rendering course archive](https://advances.realtimerendering.com/s2021/index.html), [Project Horizon empirical research](../research/22-project-horizon-empirical-findings.md).

## Interpreting terrain evidence

Check the [GPU qualification handoff](../docs/GPU_QUALIFICATION_HANDOFF_2026-12-30.md) for the exact revision and camera set. Ordinary versus clustered rendering on one backend tests a different property from D3D12 versus Vulkan parity. Keep both comparisons separate from curved-shadow failures and from frame time.
