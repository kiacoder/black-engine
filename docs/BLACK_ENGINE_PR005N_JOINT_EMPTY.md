# PR005-N — certified empty-space skipping in joint aerial transport

**Date:** 2026-11-27  
**Status:** implemented, native-tested, experimental and opt-in.

## Implementation

A dedicated Vulkan joint aerial shader ports the conservative `certifiedEmpty` query and density path from BC018-D/E into the combined atmosphere + planetary-cloud renderer. It reads the existing compact solar receiver-table tail at storage binding 15. The table contains conservative upper bounds produced by `BuildPlanetaryWeatherRefinedBoundsV1`; the shader skips cloud-noise and detail-density work only when the certificate proves the sample contributes zero cloud density.

The variant also uses the exact shared gradient atlas from PR005-M at sampled-texture binding 8. The renderer exposes `SetWeatherJointEmptySolarV1` and `weatherJointEmptySolarActive`. Enabling it automatically enables the gradient atlas and incremental occupancy construction, avoiding a synchronous 64-cell build hitch.

Selection is deliberately narrow:
- Vulkan only.
- Cloud coverage 20–30% inclusive.
- 15–19.9% stays on gradient-atlas-only: an initial 15% comparison was neutral/slightly slower.
- Above 30% falls back to the existing gradient or original path.
- D3D12 remains on the original HLSL joint shader.

The occupancy window is populated one cell per frame. The 1080p acceptance filled all 64 cells over 64 frames; measured wall time for the warm-up was about 5.97 s across those frames, with the last individual cell build taking 2.78 ms. This is distributed work, not a single-frame 64-cell build. The existing 64 view samples and 12 solar fallback samples remain unchanged.

## Quality and fallback validation

- Vulkan smoke: 21/21 RGBA16F comparisons passed; all were byte-exact.
- D3D12 smoke: 21/21 byte-exact; empty shader never selected.
- Vulkan native 1080p: 21 comparisons passed under the established one-FP16-ULP replay tolerance. 18/21 were byte-exact; the three 25% selected captures differed by at most 0.000488281 linear-HDR (one FP16 ULP). No sample-count or resolution changes.
- Coverage boundary 19.9%/20% verified; the empty variant selects at 20% and 25%, not at 19.9%, 30.1%, 45%, or 100%.
- Explicit toggle and low-Sun procedural fallback passed.
- The certificate is conservative; uncertified cells and unsupported windows always use the original procedural density path.

## Native Vulkan 1080p timing

Six ABBAAB runs at 25% coverage, 12 serial-matched Frame/Weather timestamp samples per run. Median of the three per-run p50 values:

| Scope | Gradient atlas only | Gradient atlas + empty certificate | Change |
|---|---:|---:|---:|
| Weather GPU | 34.8147 ms | 34.6547 ms | 0.46% lower |
| Frame GPU | 35.0155 ms | 34.7775 ms | 0.68% lower |

An earlier run showed a larger improvement, but the subsequent controlled repeat did not reproduce it. The current result is within run-to-run variation and does **not** demonstrate a robust speedup. The 15% path was slightly slower in an earlier trial, which is why the selection threshold now starts at 20%.

## Decision and next work

Keep this as an opt-in experiment; do not promote it as a proven performance win. The quality path is conservative, but its extra occupancy lookups and incremental table maintenance currently offset most of the GPU work saved.

Next PR005-O: profile and reduce the joint shader's atmospheric transport cost. Inspect `planetaryInterval` and the per-sample atmosphere LUT work for coefficient hoisting, reuse, and ways to decouple cloud-density evaluation from atmospheric integration without changing the 64/12 sampling contract.
