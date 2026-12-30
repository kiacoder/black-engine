# VQ012 - Reduced-copy density texture upload

**VQ012 implementation (2026-11-24):** Aligned no-mipmap material upload uses existing immutable RGBA bytes directly as CreateBuffer initialData, offset zero and tight pitch (2304*4=9216 bytes, 256 aligned), avoiding two 27 MiB intermediate allocations/copies for density atlas. D3D12/Vulkan HostVisible CreateBuffer copy data synchronously; GPU copy and resource lifetime unchanged. Mipmapped and unaligned paths unchanged. Release build and native tests initiated; results pending. No commit/push/reset/clean.


**VQ012 final (2026-11-24):** Recovered persistent CTest log after process session expired: six rebuilt native cloud tests and shader sync PASS; legacy material executable also passed but was not freshly linked, so not counted as new material validation. High-extinction max RGB unchanged 11/1/1. Mean CPU publication resolve D3D12 7.3174ms, Vulkan 3.825ms vs VQ011 38.4103/45.24555ms (different sessions, not isolated causal comparison). Async first-miss Render() .6013/.7815ms; sync 198.596/186.285ms. All source changes local.

## How to read this experiment

Distinguish synchronous first-use time from the time an asynchronous caller waits. Check the first frame that actually uses the result. See the [weather implementation](../engine/black_horizon_weather_environment.cpp) and [renderer](../engine/renderer.cpp) for the current paths. Historical timings apply only to the configuration recorded above.
