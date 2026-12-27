# Black Engine Research 31 — Nanite, Virtualized Geometry, and the Black-Mesh Design Transfer

**Research record date:** 2026-12-27
**Scope:** Consolidates and extends repository research 01 (real-time geometry virtualization), research 11 (Nanite deep dive), and research 20 (Black-Mesh continuous LOD/GPU LOD atlas).
**Status:** Research synthesis and engineering recommendations. It is not a claim that Black Engine has Nanite parity. Existing implementation status is stated separately from proposed work.

## 0. Executive summary

Nanite is not simply “automatic LOD” or a fast triangle renderer. It is a complete virtualized-geometry system whose success depends on a coordinated offline representation, a runtime-selectable hierarchy, conservative visibility, a visibility/material pipeline, and a residency system that can always provide a valid coarse representation.

The most transferable lessons for Black Engine are:

1. Treat hierarchy quality and conservative error as first-class asset data. Runtime cleverness cannot repair a poor hierarchy.
2. Keep the CPU asset/build path deterministic and validate source-triangle ownership before optimizing the GPU.
3. Select a non-overlapping hierarchy frontier. Every visible source region must be represented exactly once, with a resident fallback.
4. Separate visibility selection, page requests, IO, upload, fence completion, and eviction. “Requested” is not “resident.”
5. Build the ordinary hardware-raster path first. A compute software rasterizer is a later specialization whose value must be measured on target GPUs.
6. Make material evaluation compatible with visibility-buffer indirection and analytically reconstructed derivatives; do not assume conventional pixel-quad derivatives survive a visibility-buffer pipeline.
7. Do not copy Nanite's platform-specific implementation details without profiling. Persistent threads, atomics, workgroup shape, and raster thresholds are architecture-dependent.
8. Treat displacement as a possible data-compression/representation strategy, not merely a visual effect. Tight conservative displacement bounds are essential for culling.
9. Keep “implemented,” “tested on a fixture,” “integrated,” “streamed,” and “production-qualified” as separate claims.

## 1. Research lineage and evidence policy

This record combines three existing repository sources:

- [Research 01 — Real-Time Geometry Virtualization](01-geometry-virtualization-sota.md): Nanite's 2021 architecture and foundational virtualized-geometry concepts.
- [Research 11 — Nanite Deep Dive](11-nanite-deep.md): later Nanite tessellation/displacement, Bevy's public reimplementation lessons, and UE 5.4–5.6 evolution notes.
- [Research 20 — Black-Mesh Continuous LOD and GPU LOD Atlas](20-black-mesh-continuous-lod.md): Black Engine's own hierarchy, frontier selection, seams, atlas, and GPU traversal work.

Evidence labels used here:

- **Publicly documented:** stated in Epic's public talks/docs or the cited paper/deck.
- **Open implementation observation:** reported by a public implementation author; useful engineering evidence, not proof of Epic's internal code.
- **Black Engine measured/implemented:** supported by repository code/tests or dated project records.
- **Recommendation:** proposed architecture or next gate, not implemented fact.
- **Unverified/inferred:** plausible interpretation that must not be presented as confirmed internals.

The detailed internals of Nanite are not fully public. The SIGGRAPH 2021 deck and HPG 2022 talk are the principal public technical descriptions. Later feature claims must be checked against the exact engine version and official docs; community summaries are not equivalent to shipping documentation.

## 2. Nanite's problem statement

Traditional mesh rendering has several scaling costs:

- Artists author multiple discrete LOD meshes or accept overdraw/triangle cost.
- CPU draw submission and per-object state changes can become expensive.
- GPU work is wasted on hidden, off-screen, back-facing, or subpixel geometry.
- A single static mesh representation is often too coarse for close views and too expensive for distant views.
- High-detail geometry consumes memory even when only a small fraction is useful at a given view.
- A simplifier alone does not solve runtime visibility, streaming, material shading, or safe fallback.

Nanite's answer is a virtualized representation: source geometry is converted into many small clusters and a hierarchy of approximations. The runtime selects only a view-appropriate cut, culls it, and renders the selected geometry through a specialized visibility/material path.

## 3. Offline asset representation

### 3.1 Clusters and partitioning

The 2021 public presentation describes leaf clusters containing up to 128 triangles, with vertex counts constrained by the GPU primitive-processing path. Clusters are small enough to cull and address independently, but large enough to amortize metadata and dispatch overhead.

The source mesh is partitioned using a mesh-dual graph: triangles are graph nodes and shared edges/vertices define adjacency. A graph partitioner such as METIS can group connected triangles while limiting cross-cluster boundaries. The target is not simply maximum vertex reuse. A virtual-geometry cluster should also minimize difficult boundaries and fit the runtime's fixed limits.

**Open implementation lesson (Bevy):** meshoptimizer's ordinary meshlet builder optimizes for conventional meshlet goals, not necessarily virtual-geometry hierarchy quality. The Bevy author's public notes describe a METIS recipe with shared-vertex-weighted adjacency, UFactor=1, and deliberate partition-count undershoot. The author also reports moving from 64v:64t toward 255v:128t in that implementation. These are implementation-specific observations, not proof of Nanite's exact cluster limits.

**Black-Mesh recommendation:** keep cluster limits configurable by target backend/profile. Start with a conservative bounded cluster size and measure:
- triangles and unique vertices per cluster;
- boundary edge count and shared-vertex count;
- cluster surface area and spatial extent;
- simplification success rate;
- per-cluster decode bytes and culling false-positive rate;
- hierarchy parent coverage and source ancestry.

Do not hard-code a public implementation's cluster limits as a universal optimum.

### 3.2 Hierarchy construction and DAG quality

Nanite's published hierarchy is not a naive independent-LOD list. The public SIGGRAPH account describes repeated grouping, merging, simplification, and repartitioning. Parent representations are generated from child groups, and group boundaries change between levels. This helps prevent a permanent locked-boundary pattern from accumulating simplification defects.

A directed acyclic graph (DAG) can share lower-level representations among multiple parent groups. It is more flexible than a strict tree, but more difficult to build, validate, traverse, and stream. A poor hierarchy can cause:
- tiny clusters that cannot be merged efficiently;
- high boundary complexity;
- uneven simplification quality;
- poor spatial locality;
- excessive metadata and page fragmentation;
- unstable or overly conservative projected error.

**Critical lesson from Bevy's public engineering journal:** hierarchy/DAG quality is one of the hardest and most important parts of virtual geometry. Do not begin with a sophisticated rasterizer while the cluster graph and approximation structure are still weak.

### 3.3 Simplification and attribute preservation

The foundational Nanite deck describes QEM-based simplification and repeated reduction of grouped geometry. Position-only error is insufficient for production assets. A usable reducer must account for or preserve:
- normals and hard edges;
- UV seams and texture density;
- material boundaries and section IDs;
- thin surfaces and silhouette-critical features;
- vertex colors and custom attributes;
- skinning/deformation constraints when applicable.

A scalar error estimate must be conservative enough for runtime selection. Parent error must be monotonic relative to child error along a coarsening path. The estimate should be calibrated in projected pixels, with scale, view depth, FOV, viewport height, and near-plane behavior accounted for.

### 3.4 Parent/child boundary strategy

A hierarchy is not correct merely because each parent mesh looks plausible in isolation. The selected frontier must cover the source without holes, overlaps, or ancestor/descendant double drawing. Boundaries between different LOD levels must remain compatible.

Nanite's hierarchy construction reduces persistent boundary issues through changing group boundaries. Black-Mesh currently has a distinct seam-repair strategy: neighbor balancing, shared source-edge detection, insertion of collinear boundary vertices into coarse edges, and transactional retriangulation. This is a legitimate independent design, but its documented limits include straight/collinear boundaries and a restricted attribute model.

**Recommendation:** keep topology ownership, frontier validity, and seam generation as independently testable systems. Add fixtures for curved/non-planar boundaries, multi-patch corners, material seams, normals, UVs, and failure rollback before calling the seam system general.

## 4. Runtime selection and culling

### 4.1 Error-driven frontier selection

A view-dependent selection rule chooses the finest representation whose projected error is below a target threshold. A useful approximation for world-space error e at depth z is:

pixel_error ≈ e * viewport_height / (2 * z * tan(vertical_fov / 2))

The real implementation must account for object transforms, nonuniform scale, bounds, near-plane clipping, and conservative depth. Hysteresis helps avoid rapid switching but cannot conceal invalid coverage.

The output is a *frontier*: a non-overlapping set of hierarchy nodes/clusters that collectively represents the visible source regions. Validate:
- no selected ancestor and descendant overlap;
- every visible source region has exactly one selected owner;
- the frontier is complete;
- all selected payload is resident or has a valid coarser fallback;
- error is conservative and monotonic.

### 4.2 Instance, cluster, and occlusion culling

The published Nanite architecture describes hierarchical instance culling, cluster culling, and previous-frame hierarchical-Z occlusion. Its two-pass strategy reuses previous visibility, constructs an HZB, then identifies newly visible/disoccluded work and updates the depth representation.

Culling correctness depends on conservative bounds and depth convention. A reversed-Z HZB and conventional-Z HZB require different reductions and comparisons. A stale HZB can reject newly visible geometry after camera cuts, resize, fast motion, or moving occluders.

**Black-Mesh recommendation:** fail open on uncertain occlusion. Invalidate or conservatively widen occlusion after camera cuts, resize, projection changes, and uncertain history. Compare GPU culling against a CPU visibility oracle and log false negatives separately from false positives.

### 4.3 GPU-driven dispatch

A GPU-driven renderer should compact visible work and generate indirect commands without round-tripping per-cluster decisions through the CPU. However:
- counters need explicit capacity/overflow handling;
- dispatch dimensions must respect backend/device limits;
- queue compaction and prefix-sum correctness need independent tests;
- resource barriers and ownership must be explicit in D3D12/Vulkan;
- multi-view work needs a defined policy;
- device loss and stale work must not publish partial results.

The Nanite public deck describes persistent-thread approaches in its historical pipeline. Later Karis tessellation write-ups report that the persistent-thread recursive split path was removed from PC due to D3D specification/forward-progress concerns and support burden, with multipass retained on PC and persistent threads used on consoles. Treat that as a strong caution: do not assume a persistent-thread queue is portable merely because it benchmarks well on one GPU.

## 5. Rasterization and visibility buffer

### 5.1 Visibility-buffer concept

Instead of evaluating a full material for every submitted triangle, a visibility pass records compact identity for the winning primitive at each pixel. The material pass later resolves the winning cluster/triangle and reconstructs the surface attributes.

The 2021 deck describes a packed visibility record containing depth and cluster/triangle identity, with atomic depth competition in the software path. The exact encoding and path are implementation-specific and should not be copied without checking bit budgets, precision, and hardware behavior.

Benefits:
- decouples geometry visibility from material shading;
- avoids running complex material code for hidden fragments;
- can reduce vertex/material payload traffic;
- allows material work to be grouped or scheduled after visibility.

Costs:
- material resolve becomes an indirection-heavy pass;
- derivatives are not automatically the same as conventional raster pixel-quad derivatives;
- primitive identity and asset residency must remain valid through resolve;
- transparency and order-dependent blending do not fit the opaque visibility model without separate handling;
- debugging and tooling become more complex.

### 5.2 Hardware versus software rasterization

Nanite's published approach uses both hardware rasterization and a compute software rasterizer, selecting based on projected triangle size. The public presentation reports that tiny triangles can be inefficient in conventional hardware rasterization, while compute rasterization can process them more directly. The reported performance figures belong to the demo/hardware/workload and are not portable promises.

Bevy's public implementation notes report that software rasterization was often only a 10–20% gain over mesh shaders in its scenes, leading the author to recommend postponing software rasterization until late. The author also documents pitfalls:
- pixel-center inclusion tests must be correct;
- scanline variants can produce visible artifacts if edge cases are omitted;
- atomic texture versus buffer behavior is hardware/cache dependent;
- background discard in resolve can materially change performance;
- clearing large integer visibility textures may be surprisingly expensive on some APIs.

**Black-Mesh recommendation:** implement and profile the hardware/mesh-shader/vertex-indirect baseline first. Add compute raster only after a paired benchmark proves a meaningful gain on target GPUs and the software path matches the hardware path's coverage rules. Test subpixel, sliver, near-plane, degenerate, shared-edge, and high-overdraw cases.

### 5.3 Material resolve and derivatives

A visibility buffer does not provide the same interpolated values and derivatives as a conventional material pixel shader. Nanite's public account describes analytic derivative reconstruction through material evaluation, with finite-difference fallback. The public presentation reports low material-pass overhead in its demo, but this depends on material graph and workload.

Tangents can sometimes be derived from screen-space position/UV gradients instead of stored per-vertex tangent frames. This can save memory but must preserve handedness, normal-map conventions, and behavior near degenerate UVs or discontinuities.

**Recommendation:** define a material-resolve contract early:
- primitive/cluster identity and stable asset revision;
- barycentric or equivalent reconstruction inputs;
- position, normal, UV, tangent-frame reconstruction;
- derivative rules and fallback;
- material section/variant lookup;
- safe behavior for missing pages and stale IDs.

Do not silently treat unsupported derivatives as zero or reuse derivatives across primitive boundaries.

## 6. Streaming, paging, and compression

### 6.1 Residency is a correctness property

A virtualized hierarchy must always be able to draw something. A root/coarse representation and compact hierarchy metadata should remain resident. Fine detail is requested as needed. A cluster group that is only partially resident cannot necessarily replace its parent safely; the runtime needs a valid cut that respects group/page dependencies.

Separate these states:
1. logical page exists in the cooked asset;
2. page is requested;
3. IO is in progress;
4. bytes are decoded/validated;
5. upload is scheduled;
6. upload fence completes;
7. page becomes resident and addressable;
8. page is eligible for eviction only after its last GPU use.

Page requests should be prioritized by projected contribution, visibility, and distance to the current view. Eviction must be fence-safe and should not remove the last valid fallback.

### 6.2 Page layout

Nanite's public deck describes fixed-size pages that pack variable-size cluster-group pieces, with root data and hierarchy metadata treated specially. This allows bounded allocation and streaming while preserving valid replacement units.

For Black Engine, page design must account for:
- cluster payload and per-page headers;
- hierarchy links and dependency records;
- compression/decompression scratch;
- GPU alignment and upload granularity;
- fragmentation/slack;
- page fault latency;
- cache hit rate and eviction churn;
- per-view working set;
- memory budgets across geometry, textures, and render targets.

### 6.3 Compression

The public Nanite deck distinguishes runtime memory representation from disk representation. Runtime data favors random-access decode and compact quantized attributes; disk data favors stronger compression and stream-friendly ordering. The deck describes quantized positions/attributes, compact triangle/index coding, octahedral normals, implicit tangents, and GPU-side transcoding.

Bevy's public notes add an important implementation lesson: independently loadable meshlets may duplicate vertex data, then compress it. Shared quantization parameters across neighboring meshlets can prevent visible cracks; independently chosen per-meshlet position scales can produce mismatched boundaries.

**Recommendation:** keep source, cooked-on-disk, and GPU-resident representations separate. Make the decoder deterministic and fuzzable. Validate seam equality after quantization, decode random access, corruption rejection, endian/format versioning, and cross-backend parity.

## 7. Displacement and programmable geometry

Karis's 2026 public Nanite Tessellation series frames tessellation/displacement as a complementary representation strategy: simplification remains the general solution, while displacement can encode high-frequency detail compactly. In this framing, displacement can replace many explicit geometric values with a smaller displacement description.

The public series describes clusters whose triangles become patches with a displacement function. A cluster-raster stage chooses between direct rasterization, dicing, or further patch splitting. Recursive splitting uses barycentric subpatch representations and displacement bounds. The stated displacement range is important: loose bounds weaken culling.

Other lessons reported in the series:
- recursive splitting on PC moved away from persistent threads for portability/forward-progress reasons;
- programmable geometry work was kept to a small number of blocks to control scheduling and shader permutations;
- scalar per-patch work can map poorly on some architectures, requiring wave-level scheduling changes;
- interpolated normal normalization can make otherwise linear transform work more expensive;
- software-rasterized micropolygon paths have edge cases around near-plane triangles, stretched bounds, and derivative reconstruction.

**Black-Mesh recommendation:** add displacement only after the static hierarchy, culling, residency, and material resolve are robust. Start with a bounded offline displacement field and a strict artist-authored maximum range. Treat dynamic/procedural displacement as a separate milestone. Include bounds inflation in LOD error and occlusion correctness.

## 8. Feature boundaries and hard cases

Nanite's capabilities vary by engine version and feature path. Do not turn a version-specific or experimental feature into a blanket statement. Maintain a matrix for:
- opaque static meshes;
- masked materials;
- blended/translucent materials;
- foliage and two-sided geometry;
- world-position offset and programmable materials;
- displacement/tessellation;
- skinned meshes and morph targets;
- spline/deformed geometry;
- runtime geometry edits;
- ray tracing and acceleration structures;
- shadow rendering and virtual shadow maps;
- editor selection, collision, and physics representation.

The research 11 record notes UE 5.5 experimental skinned-mesh support and UE 5.6 foliage/tessellation evolution; these are dated/version-scoped observations and must be revalidated against the exact target release's official documentation before any compatibility claim.

For Black Engine, use explicit fallbacks rather than pretending all geometry types share one universal path. A practical first version can support opaque static geometry while routing transparency, unsupported deformation, and special material cases through the existing renderer path.

## 9. Related systems and what they teach

### 9.1 Bevy virtual geometry

Bevy's open implementation journal is useful because it exposes practical failure modes: DAG construction, cluster partitioning, meshlet limits, SW raster correctness, atomics, clears, compression, and asset loading. Its author explicitly recommends deferring SW raster until the hierarchy and hardware path are solid.

### 9.2 Mesh shaders and meshlets

Mesh shaders provide a programmable way to process meshlet-sized work and can simplify GPU-driven culling/draw generation. They are not themselves a virtualized-geometry system. They do not automatically provide:
- a good hierarchy;
- conservative error;
- valid frontier selection;
- paging/residency;
- material resolve;
- missing-page fallback.

Keep a mesh-shader backend as an optimization path, not as the definition of virtual geometry.

### 9.3 Ray tracing and cluster acceleration structures

Blackwell-era cluster acceleration structures and Mega Geometry directions suggest a path to connect cluster-based rendering with ray tracing. This is relevant to future Black Horizon RT integration, but should not block the raster-first Black-Mesh milestone. Build stable cluster IDs, bounds, and page ownership first; then add RT structures with their own build/update/eviction budgets.

## 10. Black-Mesh: current repository state versus Nanite gaps

The repository already contains:
- cluster building and validation (engine/black_mesh_clusters.*);
- hierarchy and parent representation (engine/black_mesh_hierarchy.*, engine/black_mesh_lod_hierarchy.*);
- projected error and selection (engine/black_mesh_geometric_error.*, engine/black_mesh_lod_selection.*);
- CPU LOD runtime and transitions (engine/black_mesh_lod_runtime.*, engine/black_mesh_lod_transition.*);
- culling and HZB (engine/black_mesh_culling.*, engine/black_mesh_hzb.*, engine/black_mesh_hzb_gpu.*);
- GPU page cache/residency and page reading (engine/black_mesh_gpu_page_cache.*, engine/black_mesh_page_residency.*, engine/black_mesh_page_reader.*);
- GPU-driven LOD and hierarchy traversal (engine/black_mesh_gpu_lod.*, engine/black_mesh_lod_hierarchy.*);
- a native cluster raster interface (engine/black_mesh_native_cluster_raster.h);
- dedicated tests for clusters, hierarchy, LOD, culling, HZB, page residency, and related behavior.

The dated research 20 record documents a GPU LOD atlas and D3D12/Vulkan traversal integration, with CPU selection as oracle/fallback. It also explicitly says the following are not yet demonstrated as a complete Nanite-like product:
- production asset streaming/page residency at scale;
- visibility-buffer rasterization and deferred material resolve;
- software rasterization parity/performance;
- broad production vertex/material attributes through seam transitions;
- ≥10M-triangle no-manual-LOD production-scale gate;
- full device-loss, lifetime, multi-view, and adversarial capacity coverage;
- fair paired Nanite comparisons.

**Important:** code presence is not proof of end-to-end feature completeness. Use docs/CURRENT_STATUS.md, current tests, and exact revision evidence before claiming any milestone is complete.

## 11. Recommended Black Engine architecture

### 11.1 Cook/build pipeline

1. Validate source mesh, topology, materials, and supported attributes.
2. Build connected base clusters under a target profile.
3. Generate hierarchy parents with deterministic simplification.
4. Preserve source ancestry and material/attribute constraints.
5. Compute conservative bounds and monotonic geometric/attribute error.
6. Build a compact hierarchy/DAG with explicit dependency groups.
7. Partition cooked payload into fixed-size stream pages.
8. Emit separate disk-compressed and GPU-decodable representations.
9. Produce an audit manifest: source hash, cooker version, schema version, cluster counts, hierarchy depth, page counts, error bounds, validation results.

### 11.2 Runtime frame pipeline (proposed)

1. Update instance transforms and view state.
2. Cull instances conservatively.
3. Traverse hierarchy and select a valid projected-error frontier.
4. Reject clusters by frustum/backface tests.
5. Query HZB with fail-open history handling.
6. Emit page requests and select only resident valid fallback data.
7. Compact visible cluster work and produce indirect commands.
8. Rasterize using the measured hardware path; optional SW path only for proven profitable triangle-size ranges.
9. Write visibility identity/depth.
10. Resolve material and reconstruct attributes/derivatives.
11. Publish page-use fences and update residency/eviction state.
12. Record counters and timings for every stage.

### 11.3 RHI abstraction

The RHI should expose explicit primitives needed by the system:
- compute dispatch and indirect dispatch;
- indexed/mesh indirect draw as supported;
- UAV/storage image atomics where available;
- integer render/storage targets and clear operations;
- resource transitions/barriers and queue ownership;
- timeline/fence completion;
- async upload and readback;
- device capability queries and limits.

Do not force all backends into the same lowest-common-denominator path if the performance characteristics differ. Use capability tiers with a deterministic fallback.

## 12. Implementation roadmap

### Gate A — hierarchy and cooker correctness
- deterministic cluster partitioning;
- QEM and attribute-aware simplification;
- ancestry and ownership validation;
- conservative monotonic error;
- curved/seam/material boundary fixtures;
- stable cooked schema and versioning.

**Exit:** exact source coverage and no cracks/holes across randomized hierarchy cuts.

### Gate B — runtime frontier and visibility oracle
- CPU reference frontier;
- GPU traversal/compaction;
- culling and HZB conservative tests;
- camera cuts, resize, transforms, multi-view;
- capacity overflow and stale-work tests.

**Exit:** GPU frontier matches CPU oracle across adversarial scenes.

### Gate C — resident page cache
- fixed-size page packing;
- root/fallback residency;
- priority request queue;
- asynchronous IO/decode/upload;
- fence-safe eviction and recovery.

**Exit:** camera flythrough under constrained memory has no holes, stalls, or unsafe eviction.

### Gate D — raster and material path
- hardware raster baseline;
- compact visibility identity;
- material resolve;
- derivative and tangent reconstruction;
- transparent/special material fallback.

**Exit:** image parity against conventional renderer within declared tolerance and measurable GPU benefit.

### Gate E — optional software raster and displacement
- compute raster for tiny triangles;
- exact shared-edge rules;
- benchmark-based threshold;
- bounded displacement patches and error bounds.

**Exit:** paired performance win on target hardware without correctness regressions.

### Gate F — production scale and comparison
- multi-million/10M+ effective-triangle workloads;
- cold/warm streaming;
- memory budgets and page fault telemetry;
- fair Unreal comparison with matched content, resolution, settings, hardware, and image quality;
- repeat runs and confidence intervals.

**Exit:** independently reproducible quality/performance/memory evidence.

## 13. Benchmark and telemetry plan

For each workload, record:
- source unique triangles and vertices;
- effective instance triangles;
- clusters generated, selected, rejected, and actually rasterized;
- frontier size and depth distribution;
- page requests, hits, misses, bytes read/uploaded, evictions, and fallback use;
- CPU cook time and peak memory;
- GPU time per stage (instance cull, traversal, HZB, raster, resolve);
- overdraw and shaded-pixel counts;
- visible image error against a high-detail reference;
- frame-time p50/p95/p99 and cold/warm split;
- GPU memory reserved/resident and upload/decode scratch;
- backend, driver, GPU, resolution, camera path, and asset hash.

Use identical camera paths and fixed assets. Compare with Unreal only after matching visual quality and feature scope. Separate unique triangles, effective instanced triangles, submitted triangles, and rasterized triangles. Never label one as another.

## 14. Risks and anti-patterns

- **Bad hierarchy:** creates poor simplification, high metadata cost, and excessive runtime traversal.
- **Nonconservative bounds/error:** causes popping, holes, and false occlusion.
- **Premature SW raster:** adds a second rasterizer and correctness burden before the bottleneck is known.
- **Persistent-thread portability assumptions:** forward-progress and scheduling behavior can differ across GPU/API.
- **Per-cluster quantization drift:** can create cracks at shared boundaries.
- **Partial group residency:** can leave missing geometry unless the parent remains selected.
- **Unsafe eviction:** can free data still referenced by in-flight GPU work.
- **Material derivative mismatch:** can break normal maps, mip selection, and procedural materials.
- **Feature overclaim:** experimental support or a bounded fixture is not general production support.
- **Unfair competitor benchmark:** comparing different assets, settings, resolution, or quality invalidates conclusions.

## 15. Primary and supporting sources

1. Brian Karis, Rune Stubbe, Graham Wihlidal, **A Deep Dive into Nanite Virtualized Geometry**, SIGGRAPH 2021: https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf
2. Brian Karis, **Journey to Nanite**, HPG 2022: https://www.highperformancegraphics.org/slides22/Journey_to_Nanite.pdf
3. Epic Games, **Nanite Virtualized Geometry**: https://dev.epicgames.com/documentation/unreal-engine/nanite-virtualized-geometry-in-unreal-engine
4. Epic Games, **Nanite Technical Details**: https://dev.epicgames.com/documentation/unreal-engine/nanite-technical-details
5. Brian Karis, **Nanite Tessellation** series (2026): http://graphicrants.blogspot.com/2026/02/nanite-tessellation.html
6. JMS55, **Virtual Geometry in Bevy 0.15**: https://jms55.github.io/posts/2024-11-14-virtual-geometry-bevy-0-15/
7. JMS55, **Virtual Geometry in Bevy 0.16**: https://jms55.github.io/posts/2025-03-27-virtual-geometry-bevy-0-16/
8. Garland and Heckbert, **Surface Simplification Using Quadric Error Metrics**, SIGGRAPH 1997: https://www.cs.cmu.edu/~garland/quadrics/
9. meshoptimizer project and cluster/meshlet tooling: https://github.com/zeux/meshoptimizer
10. Black Engine [research 01](01-geometry-virtualization-sota.md), [research 11](11-nanite-deep.md), [research 20](20-black-mesh-continuous-lod.md), [Black-Mesh findings](BLACK_MESH_FINDINGS.md).

**Source handling:** this report links to third-party papers, slide decks, and posts rather than copying them. Verify version-specific Epic documentation at the time of a feature decision. The separate Deep Research task initiated on 2026-12-27 has not yet returned its completed report into this repository workflow; this record is the repository-grounded synthesis of the two existing Nanite research tracks plus Black-Mesh's current engineering records.


## Original reports received and archived (2026-12-27)

The two original Deep Research files have now been received and preserved separately, without replacing this repository-grounded synthesis:

- [Research 32 — Nanite and Virtualized Geometry](32-nanite-virtualized-geometry-original-research-2026-12-27.md)
- [Research 33 — State of the Art in Computer Graphics](33-next-generation-renderer-original-research-2026-12-27.md)

The earlier note above saying the separate Deep Research output had not yet arrived is superseded by this archive update. Read the [Nanite wiki](../wiki/Nanite-and-Virtualized-Geometry.md) and the [broader graphics-state-of-the-art wiki](../wiki/State-of-the-Art-Computer-Graphics.md) for navigable summaries.
