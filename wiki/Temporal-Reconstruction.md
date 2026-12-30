# Temporal anti-aliasing, denoising and upscaling

**Reference article.** Temporal reconstruction uses the current sample pattern and information from earlier frames. A motion vector is a mapping with a convention, not a generic speed. Document direction (current-to-previous or the reverse), units (normalized, input or display pixels), jitter inclusion, and which pass owns the buffer. A transform without deformation or shutter information may be insufficient for animated geometry.

## Reconstruction stages
1. Jitter sample locations according to a sequence tied to the render resolution. Render current depth, color and motion.
2. Reproject history to current coordinates. Check previous validity, depth discontinuities, camera cut, resize and material/lighting changes as appropriate.
3. Reject or reduce history where correspondence is uncertain. Neighborhood clamping trades ghosting for lost detail or shimmer if too aggressive.
4. Combine estimates in a declared color/exposure domain, adjust reactive signals for difficult surfaces, and apply sharpening after reconstruction according to the chosen method.

Temporal antialiasing and temporal upscaling may share inputs, but reconstruction changes the sample lattice when render and display dimensions differ. Frame interpolation is a separate task: generated frames can change display cadence without equal improvement in simulation or input latency. A temporal denoiser for stochastic lighting should account for variance and reject invalid history rather than copying the behavior of display-level TAA.

| Failure | Red flag |
|---|---|
| Delayed silhouette after a cut | History not reset |
| Wire fence flicker | Subpixel coverage and unstable history confidence |
| Particles leave trails | Incorrect velocity or insufficient reactive history reduction |
| Detail smears only when moving | Bad motion-vector scale, sign, or jitter convention |
| Sharpening halos | Reconstruction and sharpening judged only on a static frame |

**Fixture:** script pan, dolly, fast cut, alpha foliage and moving reflective object. Compare native and reconstructed outputs over the same timeline; retain both time-domain inspection and GPU/latency metrics.

**Sources:** [Karis, High Quality Temporal Supersampling](https://de45xmedrsdbp.cloudfront.net/Resources/files/TemporalAA_small-59732822.pdf), [AMD FSR 2 integration manual](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/super-resolution-temporal/), [Acceptance fixture proposal](../research/27-acceptance-and-documentation-design-2026-12-01.md).

## Next steps

Use the [temporal debugging playbook](Temporal-Debugging-Playbook.md) for minimal test scenes and input checks.

Read the [PSSR guide](PSSR-Research-Guide.md) for a dated case study in combining analytical filtering with learned decisions.

## Compare against a recorded sequence

In the [V22 motion test](../docs/BLACK_HORIZON_QUALITY_V22_TEMPORAL_VALIDATION.md), the startup and cut controls are frames 0 and 11. Inspect them separately from the moving interval (1–7). A smaller difference from an unfiltered frame measures less change, not necessarily better reconstruction. The [native fixture](../tests/black_horizon_temporal_resolve_gpu_tests.cpp) tests specific failure modes.
