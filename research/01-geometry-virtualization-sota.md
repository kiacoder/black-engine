# Real-Time Geometry Virtualization — State of the Art

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.
### Research for Black Engine ("Black-Mesh") — 2026-11-07
Research mission: beyond-triangle rendering, virtualized geometry, GPU-driven pipelines. Sources are primary (papers/slides) wherever possible; unverified claims are explicitly marked **[unverified]**.

---

## 1. Nanite (UE5) — the shipped state of the art

### 1.1 Primary sources
- **Brian Karis, Rune Stubbe, Graham Wihlidal — "A Deep Dive into Nanite Virtualized Geometry", SIGGRAPH 2021, Advances in Real-Time Rendering** (155-page deck, definitive technical source):
  https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf
  (Video: https://www.youtube.com/watch?v=eviSykqSUUw — "GDC 2021 Nanite deep dive" is a common mislabel; the deep dive is SIGGRAPH 2021. The GDC 2021 companion was "The Making of Alpha Point".)
- **Brian Karis — "Journey to Nanite", HPG 2022 keynote** (148 pages, ~2h video): https://www.highperformancegraphics.org/slides22/Journey_to_Nanite.pdf / https://www.youtube.com/watch?v=NRnj_lnpORU
- **Epic docs "Nanite Technical Details"** (UE 5.8): https://dev.epicgames.com/documentation/unreal-engine/nanite-technical-details
- Geometry-processing companion deck (~49 pages, mesh builder pipeline): linked from https://www.wihlidal.com/projects/nanite-deepdive/

### 1.2 Architecture (verified from the SIGGRAPH 2021 deck)
**Cluster DAG build (offline):**
- Mesh is partitioned into **clusters of exactly 128 triangles** (leaf clusters). Clustering is graph partitioning of the mesh dual graph (METIS), optimizing for minimal shared-boundary edges while keeping ≤128 tris and vertex counts compatible with primitive-shader limits.
- Build loop: group N adjacent clusters → merge their triangles into one list → **simplify to 50% with Quadric Error Metric (QEM) edge collapse** → split back into N/2 clusters of 128. Repeat until one root cluster.
- Merging + splitting makes the hierarchy a **DAG, not a tree**: children can have multiple parents, and group boundaries **alternate level to level**, so locked boundary edges never persist and never collect "cruft" (a naive locked-boundary tree breaks down at deep levels). Prior art explicitly credited: **Quick-VDR (Yoon 2004)** and **Batched Multi-Triangulation (Cignoni 2005)**; rejected alternatives enumerated: Chunked LOD, skirts, Progressive Buffers, Adaptive TetraPuzzles, parallel VDPM methods.
- **Error metric**: QEM simplifier returns error estimates projected to *pixels of screen error*; error is forced **monotonic** (parent error ≥ child error) so the runtime cut of the DAG is unique and locally computable ("draw if parent error > threshold && my error ≤ threshold" — parallelizable, no DAG traversal). Karis calls making this metric perceptually correct "probably a man-year of effort" and admits it is an unprincipled heuristic mixing position + attribute (normal/UV) errors with tuned weights; a scale-invariance fix (normalizing average triangle area) was needed to make triangle counts constant across scenes.
- **LOD popping**: no geomorphing, no crossfade — subpixel error + TAA absorbs the pop.

**Runtime (GPU-driven):**
- Retained-mode GPU scene; all mesh data in a few large buffers; **hierarchical instance culling** → **persistent-threads** hierarchical cluster culling (BVH8 over *ParentError*, leaves are cluster groups; single dispatch, ~25% faster than level-by-level DispatchIndirect) → cluster culling → **two-pass occlusion culling** against previous-frame HZB (draw last frame's visible → build HZB → draw new/disoccluded → rebuild HZB). Frustum/LOD culling once; occlusion pass runs the pipeline twice, second pass tiny.
- **Visibility buffer** (Burns & Hunt lineage): rasterization writes only `depth | clusterID | triangleID` packed in a **64-bit integer**, depth-tested via a **global `InterlockedMax` atomic** — no ROP, no tile serialization, no lock. Payload must fit in ≤34 bits (this is the reason cluster IDs are small integers).
- **Software rasterizer in compute**: 1 thread/vertex → groupshared transform → 1 thread/triangle → bounding-rect half-space rasterizer writing the same 64-bit atomics. **~3x faster than hardware rasterizer** (vs fastest primitive-shader path) for micropoly; hardware is only used for clusters with edges >32 px. Reasons HW loses: rasterizers are parallel in pixels not triangles, 4 tris/clock setup limit, pixel-quad waste, PrimitiveID output path is slow. SW/HW rasterization rules match exactly (DX spec), so no cracks at cluster boundaries. Later tested work-distribution variants ("no middle ground": by the time triangle work distribution would win, HW wins).
- **Deferred materials**: full-screen pass per material, material culling via a **material-depth buffer trick** (material ID as depth, depth-equals test; console tile-classification path). Analytic derivatives (chain rule through the material graph, fallback to finite differences) replace screen-space `ddx/ddy` since pixel quads span triangle boundaries; **<2% material-pass overhead**. Tangents are not stored at all — derived per-pixel from UV gradients (Schlüler/Mikkelsen-style).
- Numbers from the "Lumen in the Land of Nanite" demo: ~900k instances pre-cull → ~3.7k post-cull; ~200k visible clusters; **25M triangles rasterized vs >1B in a legacy path**; total cull+raster ≈ **2.5 ms** and material pass ≈ **2 ms** at ~1400p internal res (4K out via TAAU), near-zero CPU.
- **Virtual shadow maps** built on the same machinery: 16k² shadow maps, 128×128 pages, texel=pixel mip selection, page allocation driven by screen pixels, multi-view rendering of all shadow maps in one dispatch chain (up to ~100x vs per-light calls).

### 1.3 Streaming / residency (verified from the deck)
- **Stream at cluster-group granularity**: a group is exactly replaced by its parents, so a group must be fully resident before any of its clusters render (otherwise holes). Variable-size groups → **fixed-size pages** (groups split into cluster-granularity "parts" spread across consecutive pages; ~1% slack at 128KB pages; clusters ~2KB, groups 8–32 clusters).
- **Root page always resident** (top of DAG) → always something to render. Full **culling hierarchy metadata always resident** (it's tiny) so the GPU can request arbitrarily deep LOD data immediately, not level-by-level.
- GPU emits **page requests with priorities** during culling traversal (including updates for already-resident pages); CPU async-reads them, adds DAG dependencies, issues IO (hardware LZ on consoles / DirectStorage-era), evicts low-priority pages, installs pages and patches GPU pointers. This is the same contract as virtual texturing (GPU requests, CPU fulfills) but with the valid-cut constraint.
- **Two compression representations**: (a) memory format — quantized, per-cluster custom vertex bit formats (per-cluster min/max ranges), rotated triangle indices (~17 bits/tri), octahedral normals, **0-bit implicit tangents**, random-access decodable; (b) disk format — generalized triangle strips (~5 bits/tri), ~30% of vertices coded as references to same/parent pages, LZ-friendly ordering, transcoded on the GPU at ~50 GB/s unoptimized on PS5.
- Size results: demo had 433M source / 882M Nanite triangles → raw 25.9 GB → memory format 7.67 GB → disk 4.61 GB (**~5.6 B/Nanite triangle, ~11.4 B/source triangle**, Kraken lvl 5). UE docs (Valley of the Ancients): average 14.4 B/input triangle; a 1.55M-tri mesh = 19.64 MB, 7.6x smaller than 4-LOD static-mesh format.
- DX12-specific: `r.Nanite.Streaming.ReservedResources` allocates Nanite's page buffer as **DX12 reserved resources** (own GPU VA space, pages mapped on demand); experimental in UE5.1–5.3, **default on supporting RHIs since UE5.5** (see https://unrealdirective.com/resources/console-variables/r-nanite-streaming-reservedresources and https://tomlooman.com/unreal-engine-5-5-performance-highlights). Streaming pool: `r.Nanite.Streaming.StreamingPoolSize`, LRU-ish eviction; no dynamic buffer resize → fixed `MaxCandidateClusters` (12 B/candidate) and `MaxVisibleClusters` (16 B/visible) budgets.

### 1.4 What Nanite still does NOT do (the shipped gaps, per Karis 2021 + 2024-2026 UE releases)
- No translucent/masked materials in the vis-buffer path (masked uses the two-pass alternative).
- Non-rigid deformation / skinning: shipped as **preview in UE5.5**, matured through 5.6; morph targets still missing.
- Aggregates (grass/leaves): screen-resolution scaling property breaks (porous volumes → overdraw); addressed gradually — **Nanite Foliage** in UE 5.7 (Nov 2025) with "Preserve Area" simplification option.
- Imposters: 12×12 octahedral atlas of vis-buffer (depth+triangleID) imposters per mesh, ~40.5 KB/mesh always resident, "would like to replace with something better" — still the tiny-instance fallback.
- Hierarchical instancing: not shipped in 2021; instances are "the new triangles" (10M instances × float4x3 = ~457 MB just transforms); distant merging still needs unique proxies.
- Pre-filtering subpixel detail (normals → roughness, partial coverage): explicitly left as future work; Karis flags **hybrid mesh-volume LODs (Loubet & Neyret 2017)** as the best-known direction — still unsolved.
- Previous-frame HZB reliance: Karis calls it "one of Nanite's biggest deficiencies" (fast camera motion, thin occluders).

---

## 2. What Nanite built on (pre-Nanite lineage)

| Technique | What was proven | Status |
|---|---|---|
| **Visibility buffer** — Burns & Hunt, JCGT 2013 ("The Visibility Buffer: A Cache-Friendly Approach to Deferred Shading", http://jcgt.org/published/0002/02/04/; GDC 2016 talk) | Store only triangleID+barycentrics; re-evaluate materials in a second pass; huge bandwidth and cache wins on dense meshes | Shipped broadly: Nanite, Frostbite-style deferred texturing, GPU Zen 4 chapters. Predecessors: decoupled shading (Burns HPG 2010), Deferred++/Dawn engine material-depth culling (Doghramachi & Bucci 2017), Stachowiak "Deferred Material Rendering System" 2015 |
| **GPU-driven rendering** — Haar & Aaltonen "GPU-Driven Rendering Pipelines" SIGGRAPH 2015 (Ubisoft Assassin's Creed Unity), Wihlidal "Optimizing the Graphics Pipeline with Compute" GDC 2016 (Frostbite), AMD GeometryFX | Instance culling, two-phase occlusion culling, draw-call compaction via compute + DrawIndirect; CPU cost decoupled from scene size | Shipped everywhere; DrawIndirectCount/ExecuteIndirect workflows now standard. Nanite's persistent-threads work queue goes beyond this (relies on undefined D3D scheduling guarantees — worked on all tested HW but is formally undefined behavior territory) |
| **Mesh shaders** — NVIDIA Turing 2018 ("Mesh Shading for greater performance…"), Wojciech Gąsiorowski (AMD) mesh-shader GDC 2018 material **[I could not verify the exact Gąsiorowski deck online; AMD GPUOpen hosts GDC 2018 mesh-shader material and a 2023-2024 RDNA mesh-shader series: https://gpuopen.com/learn/mesh_shaders/mesh_shaders-index/ — mark uncertain]** | Amplify/cull per meshlet on GPU; meshlets ≈ clusters (≤64-128 verts) | Mixed: shipping in some engines/tools (e.g., meshlet culling in production titles) but **Nanite chose compute + software raster instead**; Karis: primitive shaders/mesh shaders "can be faster but are still bottlenecked and not designed for this" for micropoly. Mesh shader adoption is still not ubiquitous; NVIDIA fast, AMD RDNA3 via dedicated units; cross-vendor fragility (DXC bugs, per-driver instability) is a recurring industry complaint **[general industry sentiment; not a single source]** |
| **Cluster culling** — back to Kumar et al. 1996 hierarchical backface culling; cluster bounds culling popularized by 2015 GPU-driven talks | Cluster-level bounds culling beats per-triangle culling; meshes as clusters is old (1996) | Core of Nanite + every modern GPU-driven renderer |
| **Virtual texturing lineage** — Sean Barrett "Sparse Virtual Textures" 2008; id Tech 5 MegaTexture (Carmack 2007-2008); van Waveren "Software Virtual Textures" 2012; UE virtual texture physical pools + virtual shadow maps | Page tables, physical page pools, LRU eviction, feedback from GPU → CPU requests | Shipped. Nanite = the same contract for geometry; VSMA pages (128×128) are VT pages for shadows |
| **View-dependent progressive meshes** — Hoppe VDPM 1997; Quick-VDR (Yoon 2004); Batched Multi-Triangulation (Cignoni 2005); Chunked LOD (Ulrich 2002); TetraPuzzles (Cignoni 2004); Progressive Buffers (Sander 2005); Mega Meshes (Sugden & Iwanicki, GDC 2011 — 100B polygon worlds) | The crack problem and its solution space: locked boundaries, skirts, dependency graphs, spatial groupings. BMT's "group/merge/simplify/split with no parent-child correspondence" is the direct theoretical ancestor of the Nanite DAG | Academic lineage; Nanite's contribution was the DAG + alternating group boundaries + METIS grouping + monotonic error + GPU parallel cut |

---

## 3. Voxel / implicit geometry — proven, then abandoned (as primary geometry)

### 3.1 The canonical work
- **GigaVoxels** — Cyril Crassin thesis (INRIA 2011) + earlier 2009 Crytek talk: sparse voxel octree (SVO) ray casting with out-of-core brick streaming, pool + page-table residency (virtually identical caching machinery to virtual texturing). http://maverick.inria.fr/Publications/2011/Cra11/CCrassinThesis_EN_Web.pdf / https://inria.hal.science/inria-00526646/
- **Efficient Sparse Voxel Octrees** — Laine & Karras, NVIDIA, I3D 2010: 2×2×2 nodes with contour/normal data for sub-voxel precision, single-pass raycast on Fermi. https://research.nvidia.com/sites/default/files/pubs/2010-02_Efficient-Sparse-Voxel/laine2010i3d_paper.pdf
- **Voxel DAGs** — Kämpe, Sintorn, Assarsson ("High-Resolution Sparse Voxel DAGs", SIGGRAPH Asia 2013): compress identical subtrees, gigavoxel scenes in a few hundred MB. **[classic result; number-level details not re-verified this session]**
- **Voxel cone tracing GI (VXGI)** — Crassin et al. 2011; shipped as UE4 VXGI plugin and NVIDIA Maxwell VXGI; **this is the part that actually shipped** — as a lighting structure next to triangles, never as geometry replacement.

### 3.2 What was proven vs abandoned and why
Proven: huge static scenes at fixed memory budgets; LOD for free from the octree; filtering (mip-like) is natural; ray-incoherence handled by tree traversal.
Abandoned as *primary geometry* (reasons, corroborated by Karis's own survey in the Nanite deck and Carmack-era commentary, gamedev.stackexchange.com/questions/74127):
1. **Uniform resampling = loss**: a 2M-poly hard-surface bust resampled to 13M narrow-band SDF voxels was 6× the data and "blobby". Sharp features need extreme adaptivity; the finest stored level is still not the authored surface.
2. **No UVs/materials story**: voxel colors and triplanar are not acceptable replacements; UV seams across voxels are a nightmare; the DCC/texturing ecosystem is triangle+UV based.
3. **Animation/deformation kills it**: DAG compression only pays for static content; animating voxels destroys sharing; "how the hell to animate them" unresolved.
4. **Fought the hardware**: GPUs are raster/texture machines; SVO raycasting is cache-miss bound, and every level deeper than pixel scale is incoherent memory traffic. Karis: "ray tracing is LogN which is nice but not enough… the cache misses won't be free."
5. Triangles + streaming kept improving; the economics never forced the switch.

### 3.3 Where implicit representations did ship
- **Media Molecule "Dreams"** — splat/point-based surfels (Evans, "Learning from Failure" SIGGRAPH 2015: https://advances.realtimerendering.com/s2015/mmalex_siggraph2015_hires_final.pdf) — shipped an entire art style built around a non-triangle representation; proves Karis's point that it works when the engine owns the art style.
- **Claybook** — SDF raytracing of dynamic clay (Aaltonen GDC 2018) — shipped, but as the game's core gimmick, not general geometry.
- **UE5 Lumen** — global SDF + voxel surface caches as an *acceleration* structure over Nanite meshes — shipped at scale, again not as geometry.
- **Nanite Displaced Tessellation** (UE5.5+): pixel-scale procedural displacement generates micropolygons at render time — the closest shipped thing to implicit/amp geometry inside the virtualized system.
- **Atomontage** (voxel engine, 15+ years, open beta announced) — still hobby/indie scale **[not independently verified as shipping production titles]**.

### 3.4 Post-mortem open items
The honest reading (Karis's own words + UE 5.5-5.7 trajectory): implicit geometry won as **auxiliary structures (SDF for GI, displacement for detail)** and lost as primary representation. The never-solved items remain: subpixel **pre-filtering of BxDF/coverage** for aggregates, and seamless ultra-distance proxies for virtualized meshes.

---

## 4. Modern alternatives & research, 2024–2026

- **Virtualized 3D Gaussians** (SIGGRAPH 2025): cluster-based LOD hierarchy for 3D Gaussian Splatting — the "Nanite of splats" pattern applied to the new representation. Real-time, composed scenes. Venue list: https://www.realtimerendering.com/kesen/sig2025.html **[paper-level numbers not verified this session]**. Signals that the cluster-DAG-with-streaming *pattern* is representation-agnostic — an important design cue for Black-Mesh.
- **Aokana: GPU-driven voxel rendering for open worlds** (ACM, Dec 2025): Sparse-Voxel-DAG (SVDAG) + LOD + streaming on modern GPUs — academic revival of the voxel path, still no evidence of a shipped game.
- **Mega Geometry** (Real-Time Live! SIGGRAPH 2025): accelerated BVH build enabling path tracing of scenes with ~100× more triangles — targets *ray tracing* scale, complementing raster Nanite. **[details unverified]**
- **DirectX Work Graphs** (shipped 2024, Windows): GPU-side thread spawning — fixes exactly the "persistent threads rely on undefined scheduling" hole Karis complained about in 2021; 2026 seminar work applies work graphs to GPU-driven procedural geometry (K. Strunz 2026). This is the most direct "missing primitive" that Nanite had to fake.
- **Mesh shaders in 2024–2026**: AMD GDC 2024 "Mesh shaders in RDNA 3"; GPUOpen article series (Dec 2023) with From-VS-to-Mesh-Shader guidance; still not a Nanite competitor — used mostly for procedural amplification and meshlet culling. Fragmented: DX12 mesh shaders (NVIDIA/AMD/Intel desktop), Vulkan EXT_mesh_shader, Apple none — portability remains the blocker for engine-architecture bets.
- **DrawIndirectCount / ExecuteIndirect GPU-driven pipelines**: fully standard by 2024-2026; combined with bindless + per-cluster culling it is the "poor man's Nanite skeleton" that many hobby Nanite clones implement (e.g., DX12 MiniEngine-based Nanite-style demos, several 2023-2025 open-source virtual-geometry projects such as Sebastian's/f1nalspace's `nanite-gpu-driven-renderer` and standard-setter blog writeups **[specific repos not individually verified]**).
- **UE trajectory 2025–2026** (Epic docs/roadmap/release notes): Nanite skinning → foliage → spline meshes; Tessellation+displacement as micropoly generation; continued compression focus ("a lot left to squeeze" — Karis 2021, still true per 14.4 B/tri docs number).

---

## 5. Streaming & residency plumbing (what to build on)

- **Nanite model**: fixed-size pages (128KB class) of cluster-group parts; root page + full culling metadata always resident; GPU-emitted prioritized requests (from culling traversal, covering the desired cut *beyond* the streaming cut); CPU adds DAG dependencies; install/evict patches GPU pointers; all resident pages live in one big buffer.
- **GPU VA APIs available today**:
  - DX12 **reserved resources** (own VA space, `CreateReservedResource`, map pages on demand) — what UE5.5 uses for Nanite's page buffer by default; also used by VT and VSM.
  - DX12 **sparse buffers / tiled resources tier 2-3** for page-table-backed buffers.
  - Vulkan **sparse memory bindings** (per-page map of a reserved VkBuffer/Image) and CUDA **VMM** (`cuMemMap`/`cuMemSetAccess`) for compute-heavy paths.
- **IO layer**: hardware LZ (consoles) / DirectStorage + GPU decompression; GPU transcoding of the disk format (~50 GB/s on PS5 in unoptimized Nanite code) with parent-page references resolved on GPU.
- **Honest note**: Nanite does *not* use OS-level virtual memory for its hot path; it's a user-space page table in one big buffer (fastest, portable). Reserved resources are an allocation-of-pages convenience, not a fundamental dependency. A new engine can do both: big-buffer page pool with manual page table (portable core) + reserved-resource backing as an optimization.

---

## 6. OPEN GAPS FOR BLACK-MESH (ranked opportunities)

1. **Aggregates & pre-filtering (leaves/grass/hair) — nobody shipped it.** Nanite's cost stops scaling with resolution for porous geometry; Karis explicitly flagged hybrid mesh-volume LODs (Loubet & Neyret 2017) and subpixel BxDF pre-filtering as unsolved. Opportunity: a Black-Mesh "cluster + subpixel volumetric shell" representation for foliage that keeps the vis-buffer pipeline. Highest visual + performance upside, hardest research.
2. **Dynamic virtualized geometry (skinning/deformation inside the DAG).** Nanite skinned meshes only landed 2025 as preview, with morph targets still missing, and DAG rebuild-per-frame is the elephant. Opportunity: cluster DAGs with per-cluster transform/animation caches, or partial DAG re-simplification on GPU each frame (work graphs make this feasible now). Any real advance here is novel.
3. **A splat/implicit-hybrid virtual geometry layer.** Virtualized 3D Gaussians (2025) shows the cluster-DAG pattern ports to new representations; nobody has shipped one pipeline that renders triangles + splats/implicits through the same cluster culling/streaming/vis-buffer machinery. Black-Mesh could make the "cluster" the universal primitive (triangle clusters, gaussian clusters, SDF-brick clusters sharing one page table and error metric).
4. **Work-graphs-native GPU scheduler.** Replace persistent threads (undefined scheduling) with Work Graphs for culling/traversal/streaming requests; still effectively unexplored in public engine architectures. Cheap to adopt, modern, differentiating.
5. **Better occlusion culling without previous-frame HZB.** Karis calls the prev-frame dependence a "biggest deficiency". Streaming HiZ with occluder fusion, or hardware-assisted per-tile occluder planes, remains open. Mid difficulty, real gains in fast-motion scenarios.
6. **Seamless ultra-distance: replace vis-buffer imposters.** Karis: "would love to replace this… truly seamless." Ray-marched proxy DAGs, or per-instance mini-DAG ray tracing with LOD, are candidate approaches. Also connects to out-of-core ray tracing (unshipped goal from 2021) now that RT hardware is 5 years faster; note Nanite's own caveat: DXR BVH format is 3-7× larger than Nanite memory format — **compressed BVH/triangle formats remain an open engineering field (Mega Geometry 2025 aside)**.
7. **Hierarchical instancing / fractal instancing.** "Instances are the new triangles" — memory of transforms and repeated structure is unvirtualized. Chunked/fractal instancing with shared DAG subtrees (DAG the *scene graph*, not just meshes) was a 2021 future-work bullet and is still not shipped. Good fit for an open-source engine with modular-kit world building.
8. **Compression ceiling.** ~14 B/source triangle (2026 docs) vs Karis's "a lot left to squeeze"; disk-format transcoding with parent-page *prediction* (not just exact-match references) was named as future work in 2021 and hasn't surfaced publicly. Self-contained, measurable, great for an engine's SSD/size story.

**Uncertainty ledger** (claims I could not fully verify this session): exact Gąsiorowski GDC 2018 deck contents; Nanite clone repo names; Virtualized-3D-Gaussians and Aokana performance numbers; Mega Geometry details; the claim that mesh-shader DXC/driver instability is a recurring industry complaint (widespread anecdote, no single citable source); Nanite streaming pool behavior across UE versions beyond the doc'd CVar.

---

*Compiled 2026-11-07 from primary sources: Karis SIGGRAPH 2021 deck (full-text extracted), Epic UE 5.8 Nanite docs (full-text), HPG 2022 keynote (search summaries; full PDF too large to parse), JCGT/Burns-Hunt references, AMD GPUOpen, SIGGRAPH 2025 course listings, and technical press.*


## Consolidated follow-up (2026-12-27)

For the later Nanite Tessellation/Bevy implementation lessons and their Black-Mesh engineering transfer, see [Research 31 — Nanite and virtualized geometry](31-nanite-deep-research-2026-12-27.md) and the [wiki guide](../wiki/Nanite-and-Virtualized-Geometry.md). This dated original record is preserved; Research 31 is the current synthesis.
