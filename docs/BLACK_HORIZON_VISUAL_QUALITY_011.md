# VQ011 - Parallel density baking

**VQ011 final (2026-11-24):** Bounded native parallel atlas generation: up to four workers including caller, dynamically assigned disjoint tile rows, std::jthread join before publication; serial oracle and non-threaded Emscripten fallback. CPU entire 27 MiB atlas exact serial/auto/four-worker parity and invalid count transactional rejection PASS. One measured bake serial 1268.05ms vs four-worker 315.538ms. Main Release and targeted tests built; focused 8/8 PASS (80.89s), 128 registered not full sweep. High-extinction exterior/entry/interior max RGB unchanged 11/1/1 both APIs. Mean edit Render() sync D3D12 428.201ms, Vulkan 412.55ms; async first miss 2.0633/1.01495ms, publication resolve 35.71-49.44ms. Different sessions, not controlled cross-session speedup; no interactive FPS claim. No commit/push/reset/clean.

## How to read this experiment

Worker count includes the caller. Compare identical atlas inputs under the same scheduler and thermal conditions. See the [weather implementation](../engine/black_horizon_weather_environment.cpp) and [renderer](../engine/renderer.cpp) for the current paths. Historical timings apply only to the configuration recorded above.
