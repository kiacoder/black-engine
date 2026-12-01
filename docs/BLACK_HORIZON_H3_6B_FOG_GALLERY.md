# Black-Horizon H3.6B-011 — Local fog gallery and actual GPU visual captures

**2026-11-24 | experimental | local/uncommitted**

## Implementation

Added shared showcase::LocalFogWeather and showcase::CreateLocalFogGallery in apps/engine/black_horizon_showcase.h. Five depth rows of three columns, spheres and pedestals, two independently authored overlapping static AABB height fog layers, physical atmosphere and Scene lighting. No terrain or sky-masking workaround. Explicit disabled layers provide no-fog baseline without the legacy empty-list fallback. New opt-in BLACK_ENGINE_H36B_LOCAL_DEMO profile in apps/engine/main.cpp and independent run-black-horizon-local-fog.cmd (optional vulkan argument); prior launchers preserved. Main Release black_engine target rebuilt successfully.

The existing native live weather fixture gained a gallery mode, sharing the same Scene authoring function. Two new CTests render 5 states per backend at 960x540 using actual GPU swapchain readback: baseline, overlap, reversed layer order, inside volume, above volumes. Four frames per state. Writes binary PPM RGB captures to build/Testing/WeatherCaptures. Requires >1% of baseline pixels to change with fog, and exact full-frame equality when reversing layer order. tools/inspect_weather_gallery.py converts these captures losslessly to individual PNGs, compares cross-API RGB, creates labeled downsampled contact sheets. Pillow is only needed for the optional inspection utility. No generated scene imagery.

## Actual evidence

- Focused Release CTest 12/12 PASS in 23.26s, including both new gallery CTests, earlier live fog, lighting, volumes, CPU foundation/composition/graph and shader sync.
- Gallery D3D12 6.85s, Vulkan 1.07s (test duration, not GPU frame time).
- 10 full-size captures saved (5 per API); reversal exact on each API.
- Baseline vs enabled fog changes 96492/518400 D3D12 pixels and 96486/518400 Vulkan pixels (RGB L1>6).
- Cross-API RGB MAE, absolute 8-bit channel scale, and max absolute channel difference:

| State | MAE | Max |
|---|---:|---:|
| baseline | .006880 | 2 |
| overlap | .006318 | 2 |
| reversed | .006318 | 2 |
| inside | .001548 | 1 |
| above | .007233 | 3 |

Actual D3D12 contact sheet inspected visually via bounded JPEG preview of PNG. Geometry fades with distance, fog is localized and thickens inside the volume. Hard AABB shape, unlit-looking materials and black lower horizon remain visually apparent. This is a controlled engineering fixture, not accepted production weather. No terrain workaround to conceal black lower horizon. No main interactive window smoke test, complete 94-test suite, monolithic RHI or Debug rerun claimed. git diff --check exit 0. Native RHI 2/2 PASS was prior H3.6B-010 result, not a new result.

## Next: H3.6B-012, first real 3D cloud density provider

Reviewed live weather architecture and registry; currently CloudDensityProviderV1 and CloudLightingProviderV1 only have no-op implementations. Keep these independent. First implement a versioned deterministic finite-support 3D density model with documented parameter units, layer placement and wind/time transform at query adapter boundary; verify CPU 3D sampling, zero outside, repeatability, time translation, serialization and invalid input rejection. Then a matching shader with numerical probes and bounded ray integration clipped by real scene depth. Keep no-op cloud fallback; do not silently enable unsupported provider, do not reuse the old sky overlay. Add separately selectable actual-Sun lighting and self-transmittance, then joint fog/cloud extinction and in-scattering with correct segment ordering before production acceptance. Translucent coverage and fog/cloud overlap remain open. Soft fog boundary design, physical sky ambient, actual high-resolution GPU timing and teardown reliability remain required. This step adds no cloud implementation.

No commit/push/reset/clean.
