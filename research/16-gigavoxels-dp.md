# Black Engine Research 16 — GigaVoxels DP (2024): Detailed Paper Read

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

**Source:** Richermoz & Neyret, *GigaVoxels DP: Starvation-Less Render and Production for Large and Detailed Volumetric Worlds Walkthrough*, PACMCGIT 7(3), Article 42 (July 2024), 11 pages. Director delivered ACM PDF; full text extracted. Archived at `research/pdfs/gigavoxels-dp-2024.pdf`. DOI: [10.1145/3675389](https://doi.org/10.1145/3675389), CC-BY 4.0.

## The key correction

This paper is **not a new way to bind sparse-texture pages** and is **not an engine-ready solution to G-MAT-1**. It is a voxel-rendering prototype using NVIDIA **CUDA Dynamic Parallelism** to overlap two kinds of GPU work: ray rendering and on-demand voxel-brick generation. Its main claim is reduced GPU starvation for that workload. The authors explicitly say Vulkan compatibility would be future work and would broaden applicability to games. Treat it as a scheduling case study, not a D3D12 technique ready to adopt.

## What they built

The paper targets very large, mostly opaque, detailed voxel worlds; it chooses a voxel volume because it has a total spatial order, easy ray marching, hardware interpolation, and natural mip/LOD. A fixed-size brick cache bounds data residency.

- **Brick pool:** 3D texture atlas of fixed 8³-voxel bricks, containing opacity plus material attributes such as color/normal.
- **Indirection:** clipmap grid of block IDs by XYZ+LOD, with states for resident, empty, missing, or being produced; an inverse table maps pool slots back to clipmap positions.
- **Other state:** per-brick last-used timestamp; free-slot list; per-pixel ray payload (distance traveled, accumulated RGBA, lock).
- **LOD:** ray-cone footprint selects the voxel resolution, analogous to mip selection. Their central space assumption is opaque objects in transparent space: visible, unoccluded bricks at similar screen-space size keep needed brick count roughly bounded.
- **Data structure choice:** clipmaps instead of octrees. Authors say clipmaps simplify implementation and improve memory coherence/neighborhood access; octrees are more compact but require root-to-leaf traversal. Clipmaps use more memory, and they do not prove them faster universally.

## The scheduling contribution

### Previous GigaVoxels-style CPU orchestration
1. Launch ray pass; rays stop at missing bricks.
2. Compact missing-brick requests and synchronize/read them for CPU control.
3. CPU launches brick production.
4. Relaunch unfinished rays.
5. Repeat.

The authors report synchronization and short, uneven batches leaving many SMs idle, especially in the frame tail.

### Their CUDA Dynamic Parallelism prototype
- A ray that finds a missing brick atomically marks it `in-production`, saves its state, releases its per-pixel lock and launches the brick-generation kernel from the GPU.
- Multiple rays requesting the same missing brick coordinate through one production task via atomic compare-and-swap.
- Brick generation computes voxels in parallel. After publishing the brick and updating indirection, it launches ray work over the brick’s screen-space bounds; pixel locks reject duplicate/redundant restarts.
- Each frame timestamps brick use; a GPU radix sort orders slots by recency; the LRU/free-list clears old mappings. The free list is 10% of pool capacity in their examples; exceeding it triggers a fallback regeneration/full-screen trace.
- The paper uses **CUDA CDP2**. It says OpenCL device-side enqueue or a compute-shader persistent-thread model might be possible alternatives, but it does not implement or measure them. D3D12 Work Graphs are not evaluated.

## Measured results — context matters

Test platform: **RTX 4080, AMD 7900X, Linux, 1500×1000**, procedural voxel scenes; 2GB brick pool + 1GB indirection + 1GB CUDA dynamic-parallelism structures, **a little over 4GB total**. This is not a GTX 1650 result or a conventional raster game benchmark.

| Scene | Static scheduling FPS | Dynamic scheduling FPS | Speedup |
|---|---:|---:|---:|
| Perlin noise | 55.7 avg | 89.5 avg | 1.6× |
| FBM | 25.3 | 39.8 | 1.7× |
| Forest | 59.0 | 71.1 | 1.2× |
| Random spheres | 24.3 | 54.3 | 2.3× |
| Aligned spheres | 16.1 | 39.2 | 2.7× |
| **Overall** | — | — | **2.1×** |

Across individual camera motions, speedup ranged **1.1–4.4×**. Their 1%-low FPS improved by the same average factor as mean FPS; absolute 1%-low FPS was about 60% of average. The largest gains were scenes/motions with synchronized disocclusion and production bursts. The instrumented GPU-core timeline had about **2% overhead**, and showed dynamic scheduling removing most idle tail time. Their workloads intentionally use a costly procedural producer and do not include view-dependent shading.

## Failure modes the paper admits

- **Rare lost pixel race:** about **one race every 1,000 frames** in their tests; a ray can see `in-production`, the brick finishes before the ray releases its lock, restart cannot acquire the lock, and that pixel never completes. Proposed 100%-sanity fix: re-run a full-screen pass until no pixels are empty.
- **Memory tax:** CUDA Dynamic Parallelism allocates about **1GB of extra structures** in their setup. Their own conclusion calls this a drawback and hopes a custom scheduler could reduce it.
- **Re-launch waste:** relaunching all rays in a brick’s screen-space bounding box restarts rays that never waited on that brick; locks stop duplicates but create incomplete warps. Better packing is future work.
- **Production peaks:** authors propose future prefetching near LOD thresholds or deferring LOD changes to next frame to smooth bursts.
- **Clipmap capacity:** simpler/coherent but uses more memory than octrees; no universal performance win is shown.

## What Black Engine should take away

**Useful for G1 (scheduler concept), not a design to copy verbatim:**
1. Measure per-core work occupancy and frame-tail starvation, not only average GPU utilization. Their timeline tool exposed the actual problem clearly.
2. A single residency entry needs explicit states (missing / requested / producing / resident / empty); CAS deduplicates requests.
3. Separate producer/consumer work can overlap; demand bursts and the frame tail are the target, not mean throughput alone.
4. Use the paper as a *counterexample to careless adoption*: CUDA CDP has large memory overhead, a rare correctness race, and is not portable to our D3D12 baseline. Reimplementing the exact scheme in D3D12/Work Graphs is not proven possible or useful.
5. Its voxel cache assumption is not our whole engine. For BM/texture streaming, the page scheduler must retain resource budgets, cancellation/priority, and strict visible-page completeness; missing pixels are a correctness failure, not an acceptable trade.

## Ledger correction

The earlier courier request framed this as "GigaVoxels DP 2024 = GPU-side tile binding." **That was wrong.** The paper does GPU-initiated on-demand voxel brick production using CUDA CDP; it does not establish sparse texture-page binding or a cross-API/D3D12 path. Corrected G1 research question: can a low-memory D3D12 scheduler overlap page production/upload with rendering and avoid the CPU synchronization tail, without CDP’s ~1GB overhead or lost-ray race?
