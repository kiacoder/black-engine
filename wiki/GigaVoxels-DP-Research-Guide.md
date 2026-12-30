# GigaVoxels DP: schedule work around missing bricks

Antoine Richermoz and Fabrice Neyret, ACM 2024. The paper compares two ways to schedule demand-driven rendering of a sparse volume. It is not a triangle mesh pipeline and is not a claim about a Black Engine implementation. [DOI and publication](https://doi.org/10.1145/3675389) · [Reviewed PDF](../research/pdfs/gigavoxels-dp-2024.pdf) · [Kiacoder's review](../research/16-gigavoxels-dp.md).

## Data contract

A camera-centered clipmap maps (brick coordinate, LOD) to a resident pool slot or a state such as empty, missing or in production. A brick stores a neighborhood of voxels; overlap/borders permit texture filtering. The reverse map identifies which virtual brick owns a physical slot. Per-slot timestamps and a free list support reuse, and per-pixel ray payloads retain traveled distance and accumulated color. Diffuse scene opacity and material values remain volume data, not mesh vertices. See PDF pp. 4–5.

## What changes in scheduling

1. A ray traverses available data. If a desired brick is missing, the ray saves its state so it can resume.
2. An atomic state transition elects one producer for that brick. Other rays must not start duplicate production for the same key.
3. Production fills a slot or marks the brick empty, then launches work over the brick's affected screen region. Per-ray state guards against processing a ray concurrently.
4. Residency needs a fallback: the prototype rebuilds capacity and can relaunch broader rendering if the free list is exhausted (pp. 5–7).

**Trade-off:** Fine-grained relaunch can reduce time spent with too little work on the GPU, but launch overhead, invalidated neighborhoods, request fan-in and cache pressure still matter. The transferable lesson is to measure occupancy and queue behavior when a camera move reveals new space. CUDA dynamic parallelism is a specific mechanism; a cross-API renderer might study an explicit queue and indirect dispatch as a separate experiment, not assume the same result.

## Interpret the results correctly

On the paper's Linux RTX 4080 setup at 1500×1000, the reported speedup against a modified static-scheduling version of the prototype spans **1.1× to 4.4×**, averaging **2.1×** over the tested cases (p. 9, Table 1). The total GPU memory was slightly above 4 GB; the authors attribute about 2 GB to the brick pool, 1 GB to indirection, and 1 GB to dynamic-parallelism allocations. The test used procedural production and pre-baked shading data. It does not establish a memory or speed advantage for unrelated scenes, platforms, or production lighting.

**Suggested experiment:** On a fixed repeated camera trace, compare steady motion, rapid reversal and a cold-cache reveal. Record unique requests, duplicate suppressions, queue stalls, residency and p95/p99, not average FPS alone. Compare an oracle without missing data against visible output. See [Virtual textures](Virtual-Texturing-Research-Guide.md) and [GPU synchronization](GPU-Synchronization-and-Frame-Graphs.md).

## Baseline for comparisons

The [local paper text](../research/pdfs/gigavoxels-dp-2024-text.txt) identifies the comparison in Table 1 as dynamic versus static scheduling. Calculate the ratio within each scene and motion pattern before averaging. A ratio of aggregate frame rates weights the cases differently. The paper’s gain is not a forecast for the mesh renderer.
