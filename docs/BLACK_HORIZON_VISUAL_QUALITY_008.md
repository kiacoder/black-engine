# VQ008 - Cache lifecycle and diagnostics

**Visual quality pass 008 (2026-11-24):** Added cache build counters, active status, CPU bake and upload-submission timers. Two native lifecycle tests passed: time, radii, peak density, placement, lighting, resize and off/on reuse; each of three shape-key changes rebuilds; successive no-readback replacements and exact original image restoration. Release engine and test targets built; 2/2 focused PASS (10.64s), 124 registered, not full sweep. Initial D3D12 bake 76.12ms/upload 5.59ms; Vulkan 61.65ms/2.10ms; largest observed bake 94.11ms. Upload CPU submission only. No commit/push/reset/clean. [Record](BLACK_HORIZON_VISUAL_QUALITY_008.md).

## How to read this experiment

CPU upload submission ends before device completion. Compare first-use cost separately from reuse. See the [weather implementation](../engine/black_horizon_weather_environment.cpp) and [renderer](../engine/renderer.cpp) for the current paths. Historical timings apply only to the configuration recorded above.
