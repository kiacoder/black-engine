# Radiance transport frontier: intervals, sparse probes and temporal reuse

Date: 2026-12-01. Research review and independently authored experiment design. The numerical references are CPU-only. No claim that Black Engine implements the cited algorithms.

## Primary literature update

- Freeman, Sannikov and Margel, [Holographic Radiance Cascades for 2D Global Illumination](https://arxiv.org/abs/2505.02041), preprint May 2025. The abstract reports a multi-level construction that combines ray intervals instead of tracing complete rays. The authors report 1.85 ms at 512x512 and 7.67 ms at 1024x1024 on an RTX 3080 Laptop. These are their results, not comparable Black Engine timings.
- Freeman and Sannikov, [Split Radiance Cascades](https://arxiv.org/abs/2607.20384), preprint July 2026. The abstract describes world-space sparse probe storage and distributing ray contributions by hit distance. This is relevant to our static local BVH problem, but different from the current per-receiver cache. Full algorithm reproduction and independent peer-review assessment remain pending.
- Lin, Kettunen and Wyman, [ReSTIR PT Enhanced](https://research.nvidia.com/labs/rtr/publication/lin2026restirptenhanced/), I3D May 2026. The authors report a two-to-three-fold improvement to their ReSTIR PT implementation, including changes to spatial neighbor reuse, path reconnection and duplicated sample correlation. Not a speed prediction for our renderer.
- Wang et al., [Gradient-Domain ReSTIR Path Tracing](https://research.nvidia.com/labs/rtr/publication/wang2026gradient/), Eurographics 2026. Research direction: reuse in gradient-domain path reconstruction. Need to check edge preservation, biased history and failure modes separately.
- Pharr et al., [Filtering After Shading with Stochastic Texture Filtering](https://research.nvidia.com/labs/rtr/publication/pharr2024stochtex/), I3D 2024. The reported method changes when filtering occurs relative to material evaluation. It motivates a separate material anti-aliasing experiment rather than a blanket change to texture sampling.
- [LightOpt](https://doi.org/10.1145/3799902.3811072), SIGGRAPH July 2026. Published abstract discusses optimizing overlapping light distributions while maintaining illumination. Consider this for authored Station 04 lighting; never delete light overlap that is required for the artistic reference or use an optimizer as a substitute for clustered culling.

Scope of reading: abstract, author project page or official published overview, not full-text reproduction. Source claims are attributed; proposed Black Engine designs below are original hypotheses.

## 1. Common radiance interval algebra

Represent a directed segment by (E,T), where E is emitted/inscattered radiance arriving at its near endpoint and T is remaining transmittance in [0,1]. For adjacent segments a then b, compose:
    E_ab = E_a + T_a E_b
    T_ab = T_a T_b

Order matters; regrouping does not in exact arithmetic. Identity (0,1), opaque foreground (E,0). For RGB use component-wise transmission when the medium model requires wavelength dependence. For constant absorption sigma and length d, T=exp(-sigma*d). For constant emission source j, E=j*(1-T)/sigma, with limit j*d as sigma tends to zero; use expm1 to avoid cancellation.

The second-wave CPU test independently checks 12,000 random scalar interval triples against nested direct evaluation. Maximum regrouping error 1.78e-15 in FP64. This is algebra only: no interpolation, occlusion handling, multiple bounce, angular quadrature or actual radiance cascade performance has been verified.

## 2. Concrete 2D lighting spike

Represent a 2D scene as a bounded set of line segments carrying visibility, diffuse color and emission. Begin with hard opaque segments, no participating medium. The reference traces a ray from each receiver at uniformly sampled angles, takes nearest segment intersection and returns source radiance or background. Angular integration weights depend on the chosen 2D lighting model; do not compare this stylized cross-section transport against physically 3D photometry.

Experiment RC-2D-A:
- 64x64 and 128x128 reference grid; 256/1024/4096 angular samples as convergence control; compare rays with segment analytic intersections.
- Build near intervals at fine spatial spacing and coarse angular resolution; further intervals at coarser spatial spacing and denser angular resolution. Treat exact interval end distance, occluder ties, angular wrap and boundary conditions explicitly.
- Start by compositing adjacent intervals from the exact same ray. Only after matching the direct reference, introduce cross-probe interpolation and compare per-region error.
- Test point-emitter near wall, doorway, thin diagonal barrier, small emitter, black box, fully emissive room, empty environment, and moving occluder. Use independent geometry and seed. Include 0/1 transmission extremes.
- Store linear HDR reference and candidate; measure mean error, percentile error, max occluded-region leak, invalid samples, memory, CPU time. Move to Vulkan/D3D12 compute only after the reference algorithm is validated.

Resource accounting example: 512x512 probes with 4 directions and RGBA16F interval payload requires 8 MiB before metadata. If each subsequent level quarters spatial count and quadruples angular count, payload per level is approximately constant; more levels still consume memory. Packing and sparse updates must be measured, not assumed free.

## 3. 3D sparse probe spike

The v31 scene costs 25.420 ms at 720p. To reach the 8.333 ms whole-frame target at native1080p, even a hypothetical 8 ms GI pass is insufficient. Separate G-buffer lighting work before selecting a transport method.

Candidate A: reference static probes plus depth/normal-aware reduced-resolution receiver evaluation. Candidate B: sparse world-space interval probes. Candidate C: conventional DDGI with relocation and distance visibility. Keep exact full-rate BVH path. Equalize light/material input, cache memory, update work, reference transport, dynamic object and camera motion. A static cache success must not be relabeled dynamic GI.

Hash-table contract for candidate B: integer cell coordinate + level + generation identifies a probe. Explicit empty/deleted states, bounded collision resolution, finite lookup count, update epoch, resource budget and stale-probe fallback. Do not mix valid radiance from a different cell or generation. Test negative coordinates, origin shifts, collision stress, eviction, thin walls and moving doors. Store probe validity and separate moment/visibility data as appropriate. Record bytes per entry, load factor and failed inserts.

## 4. Alternative sampling and material experiments

Use reservoir prototype as a weighted-sampling oracle, then compare full estimators with known integrals and identical proposal distributions. Test history with moving lights and disocclusion; record effective samples, duplication, bias and tail latency. Do not select ReSTIR PT Enhanced before implementing an unbiased reference and verifying the basic estimator.

For stochastic filtering, start with a nonlinear scalar response and compare averaging before versus after evaluating the response. The CPU test shows mean difference 0.041747 for f(x)=x^2 on 10,000 random pairs, precisely the variance term. This is not a measured GGX error. Follow with calibrated roughness/normal patches, grazing specular highlights, mip transitions and motion, using a supersampled reference. Measure temporal variance and texture-fetch cost. Reject unstable improvements.

## 5. Advancement gates

Use identical scene and settings, explicit quality preset, capture hashes, warmup and moving-camera paths. For experimental 2D, prioritize interval reference correctness. For 3D, prioritize RHI-1/2, GI-2/3 and PERF-2 before a major transport rewrite. For MAT-6, verify specular aliasing in existing raster path before introducing stochastic filtering. Related: GI-14/15, RT-1/4/5/7/8/9/13/17/18, D2-27/39, MAT-5/6, SHD-10/11, PERF-3.
