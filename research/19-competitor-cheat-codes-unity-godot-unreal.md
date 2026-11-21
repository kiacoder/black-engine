# Competitor Intelligence: Unreal, Unity, and Godot — 2026-11-15

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

> Purpose: extract publicly documented engineering techniques that can improve Black Engine. This is research and design guidance, not a claim that Black Engine has implemented these techniques. Study ideas and public technical behavior only; do not copy proprietary source. Article Zero remains absolute: Black-native code and zero third-party runtime dependencies.
>
> Research snapshot: 2026-11-15. Sources are official Epic, Unity, and Godot documentation unless explicitly identified otherwise. Some documentation is versioned ahead of generally available releases; version labels are preserved and must be checked before implementation.

## Executive verdict

The three engines have different strengths:

- **Unreal:** GPU-driven hierarchical rendering at extreme geometry scale; adaptive work distribution; render-graph scheduling; explicit streaming budgets and fallback representations.
- **Unity:** data-oriented CPU execution; chunked ECS storage; compiler-assisted SIMD; dependency-aware jobs; GPU-resident instancing and conservative temporal occlusion.
- **Godot:** layered renderer/backend architecture; escape hatches from high-level scene abstractions; cheap instancing; explicit platform-tier tradeoffs; asynchronous resource loading.

Black Engine should combine the strongest principles while retaining its own constraints: C++23, no runtime dependencies, potato-first, <5 MB rendering-core target, minimal public API, backend-neutral contracts, and measured claims.

## 1. Unreal Engine — geometry and scheduling

### 1.1 Nanite's adaptive hierarchy traversal

Epic's Nanite technical documentation describes a hierarchy walk that culls nodes, separates simple and complex instances into different GPU dispatches, and adapts how many hierarchy levels are descended based on the number of remaining nodes. Near the top of the hierarchy, where fewer nodes remain, it assigns more threads per node to keep the GPU occupied. The documented console variable r.Nanite.Culling.AdaptiveFanoutThreadBudget controls the target thread budget for adaptive fanout.

**Black-Mesh implication:** our verified level-synchronous top-down traversal is a correctness foundation, but it currently dispatches every node at every depth, including descendants of rejected parents. Compare:
1. level-synchronous dispatch (current baseline);
2. compacted visible-node frontier (append/compact per level);
3. adaptive fanout / multi-level descent for sparse upper levels;
4. a hybrid selected from frontier size and backend capabilities.

Do not assume compacted frontiers automatically win: atomics, prefix sums, barriers and extra dispatches can cost more than redundant tests for small scenes. Benchmark crossover points.

### 1.2 Geometry representation, capacity and streaming

Nanite imports meshes into hierarchical triangle clusters, chooses cluster detail at runtime, and streams detail on demand. Its documentation exposes important failure modes and design tradeoffs:
- undersized streaming pools can thrash and never settle, even for a static view;
- candidate/visible cluster buffers have capacity limits and can cause missing/blinking geometry if undersized;
- fallback meshes remain useful for unsupported paths, collision, baked lighting and ray tracing;
- quantization precision is selected relative to mesh scale and centered object coordinates to avoid cracks across modular pieces;
- detail trimming is a lossy storage/size control, not automatically a rendering-speed optimization.

**Black-Mesh implication:** capacity, residency, fallback and precision are first-class contracts. Never silently drop geometry on overflow. Prefer explicit overflow telemetry plus conservative fallback or quality reduction. Use high/low watermarks and hysteresis for residency pressure; prove recovery after camera motion stops.

### 1.3 Render Dependency Graph (RDG)

Epic describes RDG as an immediate-mode API that records render work into a graph, compiles it, then executes it. Documented capabilities include transient resources with lifetime-based aliasing, unused pass/resource culling, async-compute fences, split barriers, parallel command-list recording, validation and graph/lifetime visualization.

**Black Engine implication:** Frame Graph v0.3 compiles passes and texture lifetimes, with native texture aliasing verified, but buffer resources are not graph-owned and the production graph is narrow. The next step is a typed resource model covering buffers and images, explicit queue/access semantics, side-effect declarations, lifetime analysis, diagnostics and a safe path to parallel recording. Keep the graph optional where direct execution is cheaper.

### 1.4 World Partition and HLOD

World Partition stores a persistent world in spatial grid cells and streams cells according to streaming sources and loading ranges. HLOD substitutes proxy geometry for distant content in unloaded cells.

**Black-Mesh implication:** cluster streaming needs a hierarchy above individual clusters: spatial cells/pages, demand from one or more views, priority, in-flight limits and a coarse resident representation. Do not build an unbounded request queue or assume every requested page can be loaded immediately.

### 1.5 Task system

Unreal's Tasks system schedules dependency DAGs, supports prerequisites, nested tasks, chains/pipes and completion events.

**Black Engine implication:** a future asset/streaming scheduler should express work as a DAG (read → decompress → validate → upload → fence-retire), with bounded queues, cancellation and backpressure. This is not a reason to introduce a general job framework before a measured need exists.

## 2. Unity — data-oriented CPU/GPU cooperation

### 2.1 ECS archetype chunks

Unity Entities stores entities sharing a component layout in tightly packed archetype chunks. Queries search matching archetypes rather than scanning every entity. Structural changes move entities between chunks; command buffers can defer changes to a controlled playback point.

**Black Engine implication:** continue the SoA direction already present in Scene. For future large-scale simulation/visibility data, investigate dense component columns, stable handles separated from storage location, sparse-set or archetype options, and deferred structural mutation. Do not adopt ECS ceremony where a simpler SoA array is enough.

### 2.2 Burst + Jobs + NativeContainer safety

Burst compiles a supported subset of C# through LLVM to native code. It pairs with jobs, but can also compile suitable static methods independently of ECS. Unity's job safety system tracks container reads/writes and dependencies, rejecting conflicting writes that would otherwise race. The safety/dependency model also gives the compiler stronger information for vectorization.

**Black Engine implication:** the equivalent is not a C# compiler. It is:
- plain-data job payloads and explicit read/write ranges;
- dependency DAGs and deterministic scheduling;
- debug-time range/ownership validation;
- release-mode low-overhead execution;
- compiler-visible non-aliasing and SIMD-friendly loops;
- deterministic tests comparing parallel output with a serial oracle.

Potential workloads include cluster building, mesh preprocessing, scene updates, bounds generation and streaming decompression. Measure before building a general scheduler.

### 2.3 GPU Resident Drawer and GPU occlusion

Unity's GPU Resident Drawer uses BatchRendererGroup and GPU instancing to reduce CPU draw-call work. Its GPU occlusion path uses depth from current and previous frames, conservatively retaining an object if it is unoccluded in either frame. It is most effective when many objects share meshes and significant occlusion exists; the setup itself has costs and can regress scenes with little useful occlusion.

**Black Engine implication:** persistent GPU-resident instance/cluster metadata plus GPU-side visibility/submission is a strong target. Temporal occlusion must be conservative: camera cuts, disocclusion, moving occluders, stale depth, viewport changes and invalid history must fall back to visible. Benchmark occlusion cost against saved raster work and expose a debug view for rejected objects.

### 2.4 Render Graph resource lifetime

Unity RenderGraph passes declare resource reads/writes, support transient textures and compute buffers, and can declare async-compute passes. Handles are scoped to a graph record/execute cycle; unused resources may never be allocated if their passes are culled.

**Black Engine implication:** strengthen Frame Graph's typed resource/lifetime rules and buffer support. A transient resource should not escape its graph execution accidentally. Pass culling must distinguish pure rendering work from externally observable side effects. Async compute should only be enabled after queue/fence ownership and overlap are measured.

### 2.5 GPU culling is not universally profitable

Unity warns that GPU occlusion may increase rendering time if the scene has little useful occlusion because depth preparation and culling cost money. It also documents compatibility restrictions and fallback behavior.

**Black Engine implication:** capabilities are not performance guarantees. Add workload counters and enable/disable policy. A simpler CPU frustum path or direct path can be the best answer for small scenes, older APIs or low-occlusion workloads.

## 3. Godot — minimal architecture and escape hatches

### 3.1 Three renderer tiers over backend drivers

Godot 4 separates rendering methods (Forward+, Mobile, Compatibility) from rendering drivers. Forward+ and Mobile use RenderingDevice over modern APIs; Compatibility uses OpenGL. The tiers trade feature set and base cost against scaling behavior and platform reach. Forward+ is not necessarily fastest for low-end hardware; Compatibility can be preferable where advanced features are unnecessary.

**Black Engine implication:** maintain capability-based renderer profiles rather than one renderer that assumes the newest GPU. Black Engine's RHI already reports backend capabilities; renderer selection should use explicit feature/workload requirements, not vendor names or optimistic API-version checks. Preserve a low-cost path for older GPUs and browser/mobile targets.

### 3.2 Servers: bypass the scene abstraction when scale demands it

Godot explains that its high-level scene tree adds complexity, memory and per-node processing overhead, and that active scene-tree manipulation is not generally thread-safe. RenderingServer/PhysicsServer APIs provide a lower-level path that can be accessed from worker threads when configured appropriately.

**Black Engine implication:** keep the public scene API ergonomic, but do not force every high-volume renderer object through an individually managed high-level object. The current aggregate mesh/instancing path is directionally correct. A future low-level render submission API should accept contiguous batches and stable handles while keeping scene ownership and authoring separate.

### 3.3 MultiMesh: cheap instancing, coarse culling

Godot MultiMesh can draw thousands or even millions of instances in one operation and can be fed with a contiguous instance buffer. Its critical limitation is that the entire MultiMesh is culled as one object; individual instances do not receive independent frustum/screen culling. Splitting spatially separated populations into multiple MultiMeshes is one workaround.

**Black Engine implication:** instancing is not a replacement for spatial partitioning. Batch by mesh/material and spatial cell, then cull at cell/cluster granularity. Keep transforms and custom data in contiguous GPU-friendly buffers. This validates our combined instancing + Black-Mesh hierarchy direction, while warning against giant world-wide batches with one AABB.

### 3.4 Threading and background resource loading

Godot documents threaded resource loading with explicit request, status and progress polling. Its thread-safe API guidance distinguishes thread-safe servers from the active scene tree.

**Black Engine implication:** asset loading should have a clear worker/main-thread boundary: workers perform file IO, decode, validation and CPU preprocessing; renderer-facing resource creation/submission crosses a narrow synchronized boundary; GPU lifetime is fence-governed. Progress and cancellation should be explicit. Do not mutate live scene state from arbitrary workers.

### 3.5 Resource caching and stable identity

Godot resources are reference-counted and globally cached by resource path, so subsequent loads can reuse a cached resource while references exist.

**Black Engine implication:** Black's .bsx pipeline should separate stable asset identity from runtime residency. Cache decoded immutable asset data, share it across instances, and make eviction/residency explicit rather than coupling asset identity to a GPU allocation.

## 4. Cross-engine synthesis — what Black Engine should adopt

| Technique | Best prior art | Black Engine direction | Priority |
|---|---|---|---|
| Adaptive hierarchy work | Nanite | Compare level-synchronous, compacted frontier and adaptive fanout on identical scenes | P0 |
| GPU visible compaction | Nanite / Unity GPU Resident Drawer | Add append/compaction + count/indirect contract after RHI capability and overflow behavior are designed | P0 |
| Conservative temporal HZB | Unity GPU occlusion + Nanite culling | Build depth pyramid, temporal validity rules, conservative fallback and oracle tests | P0 |
| Typed buffer render graph | Unreal RDG + Unity RenderGraph | Extend FrameGraph to buffers, access hazards, lifetimes, aliasing and diagnostics | P0 |
| Spatially partitioned instancing | Godot MultiMesh + Unity BRG | Batch by mesh/material/cell; preserve fine culling | P1 |
| Streaming budgets and hysteresis | Nanite pools + World Partition | Budgeted pages, priority, in-flight caps, high/low watermarks, fallback representation | P1 |
| Data-oriented CPU execution | Unity ECS/Burst/Jobs | Extend SoA; use explicit job dependencies and range-safe parallel loops where measured | P1 |
| Renderer capability tiers | Godot | Define low-cost/core/advanced profiles from actual capability checks | P1 |
| Background asset pipeline | Godot loader + Unreal Tasks | DAG-based read/decode/build/upload with cancellation and backpressure | P1 |
| Diagnostics/visualizers | Nanite/RDG + Unity Debugger | Expose frontier size, cull reasons, HZB validity, page pressure, graph lifetimes and per-pass timing | P0 |

P0 means required to advance the current Black-Mesh/render-graph crown; P1 means important architecture work to schedule after P0 contracts stabilize. These are priorities, not implementation claims.

## 5. Proposed implementation campaign

### Campaign A — GPU visibility efficiency

1. Preserve current D3D12/Vulkan level-synchronous implementation as correctness/performance baseline.
2. Add GPU-visible node/cluster counters and compute-only timestamps; make readback fence-correct.
3. Prototype a compacted frontier with bounded capacity, overflow detection and correctness-preserving fallback.
4. Prototype adaptive fanout or a hybrid scheduler; do not assume it is faster.
5. Compare variants at multiple hierarchy sizes, visibility ratios, fanouts, camera paths and both backends.
6. Add conservative HZB only after depth-pyramid format, reduction, camera-cut invalidation, temporal safety and CPU-oracle contracts are written.
7. Keep simple/complex paths separate only if workload measurements show a useful split.

Acceptance: exact visible-set agreement with CPU oracle; no false-negative visibility; counters demonstrate actual work reduction; GPU p50/p95 and memory measured; no regression on small scenes; D3D12 and Vulkan hardware verification.

### Campaign B — Frame Graph v1

1. Add typed buffer resources and buffer read/write declarations.
2. Compile buffer hazards, transitions, lifetimes and alias slots.
3. Define pass side effects and pass-culling rules.
4. Add diagnostics for dependencies, resource lifetime, alias handoffs and barriers.
5. Design queue ownership/async-compute semantics before implementing overlap.
6. Benchmark graph overhead on small scenes as well as gains on multi-pass workloads.

Acceptance: native D3D12/Vulkan tests for buffer dependencies, aliasing, failure cleanup, fences, readback and queue ownership; graph-vs-direct paired benchmarks; no claimed win unless measured.

### Campaign C — streaming and residency

1. Define stable asset/page IDs independently from GPU allocations.
2. Define page format, compressed payload, decoded representation and fallback/coarse representation.
3. Build a bounded request scheduler with priorities, cancellation, backpressure and in-flight limits.
4. Track resident bytes and fence-safe eviction.
5. Add high/low watermarks and recovery hysteresis; expose cache-thrash and overflow counters.
6. Verify camera movement, static-view settling, memory pressure, IO failure and device loss.

Acceptance: sustained large-scene traversal under a declared memory budget without missing geometry, unbounded queues, unsafe reuse or permanent cache thrashing.

### Campaign D — CPU data and task substrate

Do not create a general ECS/job system just because Unity has one. Start from concrete workloads: cluster construction/hierarchy preprocessing, transform/bounds updates, asset decode/validation, and streaming request preparation. For each workload compare serial, current and dependency-aware parallel versions. Keep plain-data payloads, explicit memory ranges, deterministic output and a serial oracle. Adopt only when repeatable measurements show improvement without unacceptable binary/API/memory cost.

## 6. Risks and anti-patterns

- GPU occlusion, async compute and large instancing batches can regress workloads.
- Fixed-size GPU buffers without overflow policy can produce missing geometry.
- High-end features can impose a high base cost; capability tiers matter.
- One giant instance batch can reduce draw calls while destroying visibility granularity.
- Threading without ownership rules creates races; job dependencies, data access and GPU fences must be explicit.
- Graph compilation, barriers and scheduling have measurable overhead. Black Engine's existing 20k graph comparison is already mixed/slower on GPU in that workload.
- Do not implement a full ECS, task graph, virtual-texture system or editor pipeline before a measured subsystem requires it.
- Implementation is not verification: each path must be built, run on hardware, checked against an oracle, profiled and documented.

## 7. Source register

### Unreal Engine / Epic
- [Nanite Virtualized Geometry](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-virtualized-geometry-in-unreal-engine)
- [Nanite Technical Details](https://dev.epicgames.com/documentation/unreal-engine/nanite-technical-details)
- [Render Dependency Graph](https://dev.epicgames.com/documentation/en-us/unreal-engine/render-dependency-graph-in-unreal-engine)
- [World Partition](https://dev.epicgames.com/documentation/en-us/unreal-engine/world-partition-in-unreal-engine)
- [World Partition HLOD](https://dev.epicgames.com/documentation/unreal-engine/world-partition---hierarchical-level-of-detail-in-unreal-engine)
- [Tasks System](https://dev.epicgames.com/documentation/en-us/unreal-engine/tasks-systems-in-unreal-engine)
- [MegaLights](https://dev.epicgames.com/documentation/unreal-engine/megalights-in-unreal-engine)
- [Unreal Engine 5.7 announcement](https://www.unrealengine.com/news/unreal-engine-5-7-is-now-available)
- [Unreal Engine 5.8 release notes](https://dev.epicgames.com/documentation/unreal-engine/unreal-engine-5-7-release-notes)

### Unity
- [Burst compilation](https://docs.unity3d.com/Manual/script-compilation-burst.html)
- [Entities Graphics package](https://docs.unity.com/en-us/engine/6000.3/manual/packages-list/packages-all/pack-safe/com-unity-entities-graphics)
- [GPU Resident Drawer](https://docs.unity.com/en-us/engine/6000.3/manual/analysis/graphics-performance-profiling/in-urp/reduce-draw-calls-urp/reduce-rendering-work-on-cpu/gpu-resident-drawer)
- [GPU occlusion culling](https://docs.unity.com/en-us/engine/6000.7/manual/analysis/graphics-performance-profiling/in-urp/gpu-culling)
- [NativeContainer safety](https://docs.unity.com/en-us/engine/7000.0/manual/scripting/programming-distribute-work-threads/job-system/thread-safe-types/native-container)
- [RenderGraph in URP](https://docs.unity.com/en-us/engine/6000.3/manual/render-pipelines/universal-render-pipeline/customizing-urp/render-graph)
- [RenderGraph transient resources and async compute](https://docs.unity.cn/Packages/com.unity.render-pipelines.core%4014.0/manual/render-graph-writing-a-render-pipeline.html)
- [GPU optimization guidance](https://unity.com/how-to/gpu-optimization)

### Godot
- [Godot 4 renderer overview](https://docs.godotengine.org/en/stable/tutorials/rendering/renderers.html)
- [Internal rendering architecture](https://docs.godotengine.org/en/4.7/engine_details/architecture/internal_rendering_architecture.html)
- [Optimization using Servers](https://docs.godotengine.org/en/stable/tutorials/performance/using_servers.html)
- [Optimization using MultiMeshes](https://docs.godotengine.org/en/stable/tutorials/performance/using_multimesh.html)
- [MultiMesh class](https://docs.godotengine.org/en/stable/classes/class_multimesh.html)
- [Thread-safe APIs](https://docs.godotengine.org/en/stable/tutorials/performance/thread_safe_apis.html)
- [Background loading](https://docs.godotengine.org/en/stable/tutorials/io/background_loading.html)
- [Godot 4.6 release](https://godotengine.org/releases/4.6/)

---

**Verdict:** Black Engine's next meaningful advantage is not another renderer feature checkbox. It is a work-efficient, temporally safe, memory-budgeted GPU geometry pipeline, supported by a typed graph and an honest low-end path. The three engines provide prior art for each piece; implementation and measured tradeoffs must be Black-native.


## 8. 2026 research extension — visibility buffers and software rasterization

A particularly relevant 2026 paper appeared during this research: Schütz et al., **CuRast: CUDA-Based Software Rasterization for Billions of Triangles**, first published 2026-08-12 in Computer Graphics Forum.

The paper reports up to one billion unique triangles or four billion instanced triangles at 60 FPS on an RTX 5090, for its target workload. This is not a general game-engine benchmark and must not be compared directly with Black Engine's RTX 4060 results.

### 8.1 A visibility buffer is a bandwidth strategy, not free shading

A visibility buffer stores the identity of the visible triangle/instance per pixel, then reconstructs attributes in a later resolve pass. The JCGT paper describes a compact representation as small as four bytes per sample; CuRast discusses Nanite's 30-bit depth plus 34-bit triangle payload.

Potential advantage: the raster pass need not fetch UVs, normals, material data and other attributes for fragments that will later be hidden. This can reduce geometry-stage bandwidth compared with a conventional G-buffer.

Costs and caveats:
- The resolve pass must fetch triangle data again, reconstruct/project vertices and derive barycentric coordinates/UVs.
- Random or poorly localized triangle fetches can damage cache behavior.
- Near-plane-crossing large triangles complicate texture-gradient/mipmap estimation.
- A packed atomic depth+ID approach may depend on 64-bit atomic capabilities; that cannot be assumed across Black Engine's hardware floor.
- A compact ID must be a stable, validated mapping to cluster/triangle/instance metadata.

**Black-Mesh implication:** Spike D must compare at least:
1. hardware rasterization with compact visibility ID + depth attachment;
2. software/compute rasterization for tiny triangles;
3. a hybrid size-class path that sends small, medium and large triangles to specialized kernels;
4. conventional G-buffer output as a bandwidth and resolve-cost baseline.

The first Black-native visibility-buffer contract should specify exact bit allocation, overflow behavior, stable ID mapping, depth precision, MSAA policy, material indirection, barycentric reconstruction, derivatives/mipmap handling and fallback behavior before a production shader is written.

### 8.2 Primitive-size classification is a serious scheduling idea

CuRast uses a three-stage pipeline:
- one thread per triangle for small screen-space triangles;
- one warp per triangle for medium triangles;
- a larger cooperative group for very large or near-plane-crossing triangles.

The reason is workload balance: a single scheduling model is inefficient when triangle screen-space footprints vary enormously. The paper also reports that the approach targets dense opaque geometry, does not support blending, and scales poorly for tens of thousands of low-density meshes. Its conclusion explicitly distinguishes dense-geometry wins from general game scenes, where clustered geometry and hierarchical LOD remain important.

**Black-Mesh implication:** do not choose software rasterization for every primitive. Keep hardware rasterization for larger/ordinary triangles unless measurements show otherwise. Investigate a small-triangle compute path only after visibility-buffer IDs, depth ownership and material resolve are proven. A geometry-size histogram should drive the decision.

### 8.3 Important source links

- [CuRast — full open-access 2026 paper](https://onlinelibrary.wiley.com/doi/full/10.1111/cgf.70538)
- [The Visibility Buffer: A Cache-Friendly Approach to Deferred Shading (JCGT)](https://jcgt.org/published/0002/02/04/)
- [Hierarchical Raster Occlusion Culling (2021)](https://onlinelibrary.wiley.com/doi/10.1111/cgf.142649)
- [A GPU-friendly hybrid occlusion culling algorithm for large scenes (2023)](https://www.sciencedirect.com/science/article/pii/S014193822300166X)
- [Nanite SIGGRAPH 2021 visibility-buffer recap](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf)

**Updated verdict:** Black-Mesh should be a hybrid geometry system, not a dogmatic software rasterizer. The data should flow through the cheapest correct path for its size, material, backend and visibility characteristics. The 2026 CuRast paper is a promising research branch for dense opaque microgeometry, not evidence that brute-force software rasterization should replace our clustered hierarchy.
