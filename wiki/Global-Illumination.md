# Global illumination and radiance reuse

**Reference article.** Direct lighting reaches a surface from a source without reflecting off other surfaces. Indirect lighting includes interreflection from geometry and participates in the same energy accounting. Diffuse irradiance integrates over incident directions; specular reflection depends strongly on direction. Ambient occlusion estimates visibility, not incoming colored bounce light.

## Compare methods by missing information

| Method family | Representative data | Characteristic failure |
|---|---|---|
| Screen-space tracing | Current-depth/color and often history | Missing off-screen, hidden or disoccluded geometry |
| Irradiance probes | Sparse world points, directional irradiance and visibility statistics | Leakage across thin walls or discontinuities |
| Surface / radiance caches | Light stored on scene surfaces or in space | Cache coverage, invalidation and overly coarse angular detail |
| Path sampling with reuse | Rays, BSDF/PDF, spatial and temporal sample reuse | Noise, biased reuse or history dependence if validity/weights are mishandled |

DDGI is an example of a dynamic probe-grid family with visibility information; it is not the same mechanism as voxel cone tracing or Lumen. ReSTIR DI resamples candidates for direct-light estimation across space and time; it does not automatically solve multi-bounce GI. Screen-space SSR, planar reflection, cubemap/IBL and ray queries answer different visibility questions and are not quality-equivalent fallbacks.

A cache entry needs a producer revision, lifetime/validity rules and a strategy for newly revealed regions. Never silently retain stale lighting after major geometry or source changes. For expected source-distribution changes, run both intensity-change and geometry-change sequences. A fixed camera can make temporal failure invisible.

**Acceptance fixture:** two rooms with a sealed dividing wall, a moving occluder, a bright colored emissive patch, a mirror, and a camera cut. Compare scene-linear direct-only and GI-on controls with identical scene/camera settings; their difference is only interpretable if other passes remain invariant. Compare a high-sample physically based reference and log temporal lag and leakage, not just average image error.

**Sources:** [PBRT 4e light transport](https://pbr-book.org/4ed/contents), [Majercik et al., DDGI, 2019](https://jcgt.org/published/0008/02/01/), [Bitterli et al., ReSTIR DI, 2020](https://doi.org/10.1145/3386569.3392481), [SIGGRAPH 2022 Lumen course](https://advances.realtimerendering.com/s2022/index.html).

## Next steps

Continue with [Monte Carlo light transport](Monte-Carlo-Light-Transport.md) and [the importance-sampling exercise](Lab-Importance-Sampling.md).

Compare three distinct pieces of the pipeline in the [Lumen reading guide](Lumen-Research-Guide.md).
