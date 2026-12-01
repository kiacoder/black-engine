# Rendering frontiers: 3D and 2D light transport, GPU scheduling and temporal reconstruction

Date: 2026-12-01. Status: source-linked feasibility review, not production implementation or independent reproduction of cited papers. Scope: GI-14/15, REF-12, BU-12, RHI-12, RT, GPU research tasks, PHYS-11 and related graphics milestones. Public paper landing pages and official specifications reviewed; papers and source code remain external. No third-party code or figures copied.

## Baseline and problem statement

The local v31 Station 04 scene has 2,635,790 source triangles and 146,860 local GI triangles. With tight static GI and local reflections, median GPU time at 720p is 25.420 ms. A five-ray grazing receiver experiment costs 44.521 ms and does not fully remove the bright floor wedge. The target is 8.333 ms at native 1080p. A larger offline cache is not a solution to full-rate shading cost. First isolate timing for raster, direct light, indirect light, reflections, weather and composite. Preserve the full-rate reference path. Local reports are evidence from the unpublished worktree; they do not describe the committed executable.

## 1. Competing GI architectures

| Alternative | Evidence and trade-off | First experiment |
|---|---|---|
| DDGI | Irradiance and distance information at probes can reduce per-pixel ray cost; visibility weighting, probe placement and update lag matter. [Majercik et al., 2019](https://jcgt.org/published/0008/02/01/). | Same interior geometry; vary probe spacing, relocation and update cadence; compare against offline full-resolution transport, track light leaking and stale lighting after a door moves. |
| Surface cache | Epic documents a surface representation used for lighting scene hits and throttled updates. [Lumen technical details](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-technical-details-in-unreal-engine). Coverage, material complexity and cache invalidation are nontrivial. | Bake one wall/furniture surface patch set, measure bytes per covered square meter and revision propagation. No Nanite/Lumen parity claim. |
| Radiance cascades | The original method is a preprint; more recent [Holographic Radiance Cascades for 2D GI](https://arxiv.org/abs/2505.02041) and [Split Radiance Cascades](https://arxiv.org/abs/2607.20384) are candidate research. Do not treat 2D cost as 3D cost. | Begin with 2D line-segment scene, compare dense angular reference and cascaded interval sampling. Then assess sparse world-space probes in a separate 3D spike. |
| Reservoir resampling | [ReSTIR direct](https://research.nvidia.com/publication/2020-07_spatiotemporal-reservoir-resampling-real-time-ray-tracing-dynamic-direct) and [ReSTIR GI](https://research.nvidia.com/publication/2021-06_restir-gi-path-resampling-real-time-path-tracing) reuse candidates across space/time; visibility, proposal densities, correlation and history validity affect bias and variance. | Scalar reservoir selection oracle first; then direct emissive-light fixture with independent reference. GI paths require a separate validation. |
| Neural radiance cache | [Müller et al., 2021](https://research.nvidia.com/publication/2021-06_real-time-neural-radiance-caching-path-tracing) studies online adaptation. Training time, memory, failure recovery and scene changes compete with renderer resources. | Defer GPU model integration until conventional cache and reference path exist; compare error, update latency and VRAM with identical ray budget. |
| Gradient-domain reuse | [Wang et al., 2026](https://research.nvidia.com/labs/rtr/publication/wang2026gradient/) investigates spatiotemporal reuse in gradient-domain path tracing. | Research-only; compare temporal bias and reconstruction error on a moving light before considering production use. |

Recommended implementation: separate geometry metadata from lighting. Add depth/normal/material IDs and motion metadata to a versioned frame graph, use a reduced-resolution GI buffer with conservative surface rejection, then reconstruct and accumulate. Preserve no-history and full-resolution modes. A half-width/half-height RGBA16F buffer at 1080p occupies 4,147,200 bytes before alignment, history or metadata; two histories double that payload. Four nearest-depth candidate samples are not a complete filter: normals, depth discontinuities, material roughness, camera cut and disocclusion all need rejection. Avoid switching hard per-probe visibility into a new source of light leaks.

## 2. Ray queries, acceleration structures and sampling

RT-2: [Karras, HPG 2012](https://research.nvidia.com/publication/2012-06_maximizing-parallelism-construction-bvhs-octrees-and-k-d-trees) describes parallel radix-tree hierarchy construction. Morton sort/LBVH is a reasonable fast-build option, but static SAH BVH quality can be better. Compare build, refit, traversal and worst-case clustered geometry. Rebuild when measured traversal degradation exceeds a threshold, not merely every frame.

RT-3: quantize each node child box relative to a parent domain, round minimum outward down and maximum outward up; decode with conservative floating-point padding. Check every child is contained in decoded bounds and every brute ray hit survives. Track node bytes and visits, not just compression ratio. Degenerate parent extents need explicit representation.

GI-15 / REF-12 / RT-10: [Khronos ray tracing guide](https://github.khronos.org/Vulkan-Site/guide/latest/extensions/ray_tracing.html) and [DirectX specifications](https://github.com/microsoft/DirectX-Specs) are API references. Probe acceleration-structure and ray-query features at runtime. Start with static BLAS and instance TLAS, preserve software BVH fallback, match ray origin offsets, triangle/cutout acceptance, closest-hit tie rules and material IDs. Include AS construction, upload and VRAM in cost. Test RTX, non-RT fallback and both native APIs; do not infer availability from GPU marketing alone.

RT-4/5: weighted reservoir selection chooses a candidate with probability proportional to positive weight. Store representative, total weight, candidate count and proposal metadata. Guard zero and nonfinite weights. An isolated weighted-choice test does not qualify spatiotemporal ReSTIR; measure estimator mean, variance and bias under known integrals, moving geometry and visibility changes.

RT-7/8: adaptive allocation by measured variance requires a minimum sample floor, bounded budgets and temporal reset. Compare uniform, luminance importance and balanced multiple proposals with known analytic integrals and identical seeds. Reuse cannot conceal incorrect PDFs. RT-9: split diffuse and specular history; store moments, validity, confidence and hit distance, reject by geometric normals and reprojection. RT-13: compare six axial lobes, spherical harmonics and octahedral encoding at matched bytes; measure signed reconstruction error and negative lobe energy. RT-15/16: reference participating media and caustics are offline work; start with Beer-Lambert analytic slab, energy-conserving dielectric interface and high-sample Monte Carlo. Do not require realtime caustics for v1. RT-17: neural cache proposal above, independent training/validation fixtures. RT-18: hybrid presets must advertise capability and separate ray-query and software paths.

## 3. GPU architecture decisions

Sources: [Vulkan mesh shading](https://www.khronos.org/blog/mesh-shading-for-vulkan), [Vulkan synchronization](https://docs.vulkan.org/guide/latest/synchronization.html), [DirectX feature specs](https://github.com/microsoft/DirectX-Specs), [variable shading rate sample](https://docs.vulkan.org/samples/latest/samples/extensions/fragment_shading_rate/README.html), [CUDA multi-GPU guide](https://docs.nvidia.com/cuda/cuda-programming-guide/03-advanced/multi-gpu-systems.html).

| Task | Decision and gate |
|---|---|
| GPU-1 | Compare visibility-buffer material resolve against G-buffer and forward raster. Include alpha test, derivatives, material indirection, bandwidth and divergent shading. |
| GPU-2 | Odd-sized HZB levels use ceil-divide dimensions and include every source texel; test extrema and conservative occlusion. |
| GPU-6 | Measure submit-to-present cadence, CPU/GPU queue latency and present mode; distinguish render throughput from displayed frames. |
| GPU-8/9 | Mesh/task shaders are optional backend capabilities; start with one static cluster draw, compare same visibility and shaded output to indirect indexed draws. |
| GPU-10 | Compare sparse hardware resources with software page table. Include bind latency, residency faults, alignment and fallback page policy. |
| GPU-12 | Work graphs are backend-specific; inspect caps, start with synthetic work expansion and compare indirect dispatch before integrating. |
| GPU-13/18 | Variable-rate and foveated shading need edge, alpha, UI and temporal-history protection. Compare full-rate reference at gaze transitions; for VR measure motion-to-photon and per-eye quality. |
| GPU-14 | Selectively lower precision for bandwidth-bound metadata, never silently change depth/visibility precision. Use FP32 baseline with relative/absolute error and NaN/Inf checks. |
| GPU-19 | Multi-GPU incurs cross-device transfer and scheduling; defer on the single RTX 4060 laptop. Only reconsider with workload, hardware and measured transfer economics. |
| GPU-20 | Microtriangle software raster is a research path, not assumed faster. Compare coverage, ties, depth, clipping and small triangles on CPU oracle before GPU. |
| RHI-12 | Async compute is conditional: dependency DAG, queue ownership, barriers and overlap measured on the same frame. If compute and graphics compete for the same resources, reject negative result. |

## 4. Temporal and performance contracts

BU-12: [AMD FSR frame interpolation documentation](https://gpuopen.com/manuals/fsr_sdk/techniques/frame-interpolation/) illustrates separate presentation concerns. First stabilize jitter, motion vectors and TAA; then explore interpolation with occlusion, UI separation, latency and camera cuts. Report rendered frames and generated frames separately. Never count interpolated frames toward native 120 FPS.

Define comparison tiers: native 1080p with no upscaling or frame generation; matched output resolution with fixed internal resolution; separate feature-complete high tier. Frame timings p50/p95/p99, GPU memory, driver, thermal range, output resolution, camera path, content hashes, visual references and failed samples must accompany results. [Lumen performance guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-performance-guide-for-unreal-engine) describes its temporal upsampling assumptions; matched Unreal comparison must control those assumptions.

## 5. Experimental queue and rejection policy

Prioritize CPU proofs for conservative HZB, quantization and reservoirs; then actual GPU metadata pass and reduced-resolution GI. Include thin-wall, moving-light, camera-cut, alpha foliage and emissive cases. Report negative experiments rather than changing tolerances after seeing a failure. No performance or quality achievement is implied by this review. See [CPU experiments](../research/experiments/creative_reference_spikes.py) and [research coverage](RESEARCH_COVERAGE_2026-12-01.md).
