# State of the Art in Computer Graphics — December 27, 2026

This wiki article summarizes the second original deep-research report and turns it into an engineering map for Black Engine. It is a dated technology snapshot: preview and experimental features are labeled as such, and recommendations are not claims about existing engine implementation.

**Full original report:** [Research 33 — State of the Art in Computer Graphics for Black Engine](../research/33-next-generation-renderer-original-research-2026-12-27.md) (213 lines).

## Executive synthesis

Graphics is moving toward GPU-driven scene processing and neural computation as a first-class graphics workload. The important architectural response is not to replace rasterization with AI. It is to make the renderer capable of combining rasterization, hybrid ray tracing, path tracing, neural reconstruction, and vendor-specific acceleration while sharing scene, material, geometry, motion-vector, visibility, and history data.

The research explicitly does not assume Black Engine's current renderer, API, shader language, scene graph, platform matrix, or asset pipeline. Treat the following as opportunities to validate against the current repository.

## 1. Real-time rendering, ray tracing, and path tracing

- Keep rasterization as the portable, predictable foundation.
- Adopt a meshlet/cluster scene representation even if conventional indexed draws remain the first execution path.
- Reuse clusters for mesh shaders, GPU culling, continuous LOD, streaming, and future ray-tracing acceleration structures.
- Preserve conventional BLAS/TLAS as a compatibility path; treat clustered acceleration structures and partitioned TLAS as optional emerging capabilities.
- Study NVIDIA RTX Path Tracing as a reference architecture for staged evolution from deferred rendering to real-time path tracing, not as a requirement to replace the current renderer.

## 2. Neural rendering and reconstruction

The report identifies neural computation across denoising, neural materials, texture compression, radiance caching, upscaling, and frame reconstruction.

Keep these as separate renderer stages with explicit inputs and outputs:
- motion vectors, depth, jitter, exposure, and history;
- denoising and radiance-cache data;
- upscaling and frame-generation inputs;
- generated versus physically simulated lighting/appearance.

A neural feature should be optional, measurable, and quality-validated. Do not make gameplay correctness depend on generated presentation frames.

## 3. Materials, shaders, and asset representation

**Slang** is a strong candidate for a controlled evaluation: HLSL compatibility, modules, reflection, cross-backend targets, generics, and automatic differentiation. Pin exact compiler and language versions; adopt incrementally rather than replacing a mature shader pipeline in one step.

**OpenUSD + MaterialX/OpenPBR + Slang** is a promising division of responsibilities:
- USD for authoring and scene interchange;
- MaterialX for portable material graphs;
- Slang for runtime shader implementation.

Keep USD as an import/authoring boundary unless the engine has a concrete reason to adopt its full composition model at runtime.

For runtime delivery, track glTF's evolving large-scene and streaming work. Compile imported content into an engine-native cooked representation; do not assume the interchange format must also be the runtime format.

## 4. GPU APIs and cross-platform strategy

Use capability-oriented abstraction rather than treating APIs as interchangeable. Discover capabilities such as mesh shaders, ray queries, ray pipelines, cooperative matrices, async compute, sparse resources, GPU-generated commands, bindless indexing, acceleration-structure update modes, and neural inference.

- **Vulkan:** broad cross-vendor portability and a strong desktop/Linux baseline.
- **Direct3D 12:** fast-moving GPU-driven and ray-tracing capabilities; some clustered geometry/PTLAS features in the report are preview/forward-looking.
- **Metal:** its own first-class architecture, including Apple-specific mesh and machine-learning facilities.
- **WebGPU:** a constrained portability target, not the feature baseline for the desktop renderer.

Keep backend-specific optimizations behind explicit capability tiers and deterministic fallbacks.

## 5. Tooling, profiling, and validation

Renderer observability is foundational, not a late optimization feature. Add stable GPU markers, named timing scopes, capture identity, and reproducible scenes. Use vendor tools where available: PIX, Nsight Graphics, Radeon GPU Profiler, and Xcode/Metal tooling.

A benchmark suite should isolate:
- raster throughput and overdraw;
- shader/material complexity and divergence;
- meshlet culling and geometry streaming;
- skinning and animation;
- acceleration-structure build/update and ray traversal;
- lighting, denoising, and temporal reconstruction;
- memory pressure and disocclusion.

Record CPU submission time, per-stage GPU time, VRAM/resident memory, bandwidth-sensitive passes, occupancy/register pressure, image quality, backend/driver, asset hash, resolution, and camera path. FPS alone is not enough.

## 6. Opportunity map and suggested order

The original report's priority sequence is:

1. **P0 — renderer observability and foundations:** capability discovery, render-graph timing, GPU markers, stable motion vectors, deterministic benchmark scenes.
2. **P1 — reusable geometry and shader foundations:** cluster/meshlet pipeline, Slang evaluation, reference path tracer, hybrid ray tracing, reconstruction interface.
3. **P2 — interoperability and GPU scene management:** OpenUSD/MaterialX import, GPU-driven acceleration structures, radiance-cache research.
4. **P3 — emerging/preview capabilities:** clustered DXR/PTLAS, neural radiance caching, neural materials and texture decoding.
5. **Research track:** learned light-transport embeddings and general-purpose 3D neural representations.

This order is a recommendation from the research, not a committed Black Engine roadmap. Check current repository status and benchmark before selecting implementation work.

## 7. Related original research

- [Research 32 — Nanite and Virtualized Geometry](../research/32-nanite-virtualized-geometry-original-research-2026-12-27.md)
- [Research 33 — State of the Art in Computer Graphics](../research/33-next-generation-renderer-original-research-2026-12-27.md)
- [Research 31 — Nanite and Black-Mesh synthesis](../research/31-nanite-deep-research-2026-12-27.md)
- [Nanite and Virtualized Geometry wiki](Nanite-and-Virtualized-Geometry.md)
- [Black-Mesh Research Trace](Black-Mesh-Research-Trace.md)

## Source and freshness note

Research 33 is a point-in-time report dated December 27, 2026. Its cited API and product features may change, and preview/experimental features must be rechecked against official documentation and target hardware before adoption. The original report is preserved separately so its detailed citations and wording remain available.
