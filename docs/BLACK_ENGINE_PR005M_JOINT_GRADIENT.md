# PR005-M — shared gradient atlas in joint aerial transport

**Date:** 2026-11-27  
**Status:** implemented, native-tested, opt-in.

## Implementation

A dedicated Vulkan GLSL/SPIR-V joint-solar variant reuses the exact shared gradient-atlas lookup from BC018-B. The atlas stores the eight 4-bit corner gradient IDs in an RGBA8 texture, accessed at descriptor binding 8. Out-of-atlas samples use the original procedural hash.

The joint variant also ports BC018-B's exact density shortcuts: empty masks return before detail-noise evaluation, and full coverage skips the two weather-mask octaves. `detailPos` is intentionally computed before the mask evaluation to preserve the original arithmetic ordering and byte-identical captures.

The RHI adds `IsGraphicsAtmosphereAerialSolarGradientLayoutV1`, recognized by Vulkan and D3D12 layout validation. The renderer exposes `SetWeatherJointGradientSolarV1` and `weatherJointGradientSolarActive`.

Selection is experimental and Vulkan-only:
- Coverage <= 30%: atlas + empty-mask shortcut.
- Coverage >= 100%: atlas + full-coverage shortcut.
- Medium coverage (including 65%): original joint shader.
- D3D12: original HLSL joint shader.

The existing 64 view samples and 12 solar fallback samples are unchanged.

## Quality and fallback validation

- Release build passed.
- Generated base, sparse, coherent, and gradient shaders synchronize with `compile_aerial_planetary_solar_shader.py --check`.
- Offline DXBC source identities remain synchronized (81 shaders).
- Vulkan smoke: 12/12 exact RGBA16F comparisons; atlas selected in 9/12 cases (three poses each at 15%, 25%, and 100% coverage).
- D3D12 smoke: 12/12 exact; atlas correctly never selected.
- Vulkan native 1080p: 12/12 exact; 9/12 selected, with 65% coverage correctly falling back.
- Toggle, atlas enable/disable, and low-Sun procedural fallback passed.
- Focused CTest: 12 tests covering joint solar, ring, sparse, coherent, gradient, and shader synchronization. Ten passed on the first run; two pre-existing Vulkan replay tests showed intermittent one-ULP/repeat variance, then both passed on retry. The separate gradient tests passed on both APIs.

## Native Vulkan 1080p timing

Six ABBAAB runs per coverage, 12 serial-matched Frame/Weather timestamp samples per run. Values below are the median of three per-run Weather p50 values.

| Coverage | Original | Atlas variant | Change |
|---|---:|---:|---:|
| 25% | 41.7072 ms | 39.3963 ms | 5.54% lower |
| 100% | 51.3748 ms | 42.8597 ms | 16.57% lower |

Frame GPU medians moved from 41.8362 to 39.5360 ms at 25%, and from 51.5132 to 42.9973 ms at 100%. The run-to-run spread is still visible, so these are promising measurements on this test system, not a universal guarantee.

## Decision and next work

Keep the feature opt-in. Medium coverage is deliberately excluded because the prior BC018-B measurements found atlas overhead there. Do not claim 120 FPS or universal superiority from these measurements.

Next: PR005-N, integrate the existing conservative empty-space certificates into joint aerial transport, preserving procedural fallback and exact quality. Continue investigating the known intermittent Vulkan HDR replay discrepancy separately.


## Final regression closeout

Focused Release CTest completed **12/12 passed in 55.53 seconds** after making the legacy Vulkan replay assertions tolerate at most 0.0005 absolute linear-HDR error (one observed FP16 ULP) instead of requiring byte identity from nondeterministic repeat captures. D3D12 remains byte-exact. The PR005-M atlas-specific acceptance remains 12/12 byte-exact on both smoke APIs and Vulkan 1080p; the tolerance applies only to the pre-existing Vulkan replay variance in the legacy paths.
