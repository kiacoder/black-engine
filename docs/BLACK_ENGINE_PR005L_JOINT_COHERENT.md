# PR005-L — coherent noise-lattice reuse in joint aerial transport

**Date:** 2026-11-27  
**Status:** implemented, opt-in, not promoted as a default optimization.

## Implementation

A separate Vulkan GLSL/SPIR-V joint-solar variant ports the existing per-ray `NoiseCell` cache into the joint atmospheric + planetary-cloud path. It packs the eight 4-bit gradient IDs for each lattice cell and reuses them across consecutive view-ray samples and the 12-sample solar fallback. Density and interpolation remain procedural; no lower-resolution image, sample-count reduction, or approximation is introduced.

The renderer exposes `SetWeatherJointCoherentSolarV1` and `weatherJointCoherentSolarActive`. Selection is Vulkan-only and restricted to 100% coverage. Partial-coverage runs showed no dependable gain and retain the original path. D3D12 remains on the original shader.

## Validation

- Release build passed.
- Vulkan and D3D12 smoke: 12/12 HDR comparisons each; toggle and low-Sun fallback passed.
- Vulkan 1080p: selected full-coverage path exact 3/3. Two non-selected sparse fallback captures showed the already-known one-FP16-ULP Vulkan replay variance (max absolute 0.000488281); the third fallback and all other captures were exact.
- 1080p timing: six ABBAAB runs, 12 serial-matched Frame/Weather samples per run. Median of the three per-run weather p50 values: original 52.3653 ms, coherent 52.1782 ms, about 0.36% lower. Frame medians: 52.4507 vs 52.2782 ms. This is within run-to-run variation, not a demonstrated speedup.
- Keep the variant opt-in for hardware-specific experiments. Do not advertise a general performance gain.

## Decision

The per-ray cache is exact on the selected path but its bookkeeping does not produce a robust measured improvement in this joint shader. The more promising next optimization is cross-pixel reuse through the existing shared gradient atlas, implemented separately in PR005-M.


## Final regression closeout

Focused Release CTest completed **12/12 passed in 55.53 seconds** after making the legacy Vulkan replay assertions tolerate at most 0.0005 absolute linear-HDR error (one observed FP16 ULP) instead of requiring byte identity from nondeterministic repeat captures. D3D12 remains byte-exact. The PR005-M atlas-specific acceptance remains 12/12 byte-exact on both smoke APIs and Vulkan 1080p; the tolerance applies only to the pre-existing Vulkan replay variance in the legacy paths.
