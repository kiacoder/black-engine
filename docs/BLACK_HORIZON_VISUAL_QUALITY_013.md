# VQ013 - Bounded residual-radiance early termination

**VQ013 implementation (2026-11-25):** Opt-in bounded residual-radiance early termination for lit standalone and joint fog/cloud view marches. Reuses reserved fogSunDirection.w flag; per-ray residual bound includes absolute HDR background, upper bound on cloud source (max HG phase or isotropic, zero-to-one solar transmission), and joint fog source. Stops only when remaining contribution <= .00025 linear HDR in the model; 64-step reference unchanged by default, no change to solar march or constant-light standalone path. Two native fixtures compare dense exterior/entry/interior cloud with/without fog, max RGB <=2 and MAE <=.1, then A/B/B/A weather GPU timings. Generated validated SPIR-V; Release build and tests started, results pending.


**VQ013 final (2026-11-25):** Initial standalone A/B images passed, joint fixture rejected for missing sky-fog setup; corrected fixture to enable required sky fog and atmosphere, no renderer validation or threshold relaxed. Both rebuilt adaptive tests PASS (12.84s), all 12 camera/configuration/API comparisons max RGB <=1, max MAE .0048546. Dense joint interior 1080p weather-only GPU mean two run medians fixed->adaptive D3D12 15.53765->4.94592ms, Vulkan 18.3754->5.53661ms. Earlier freshly rebuilt HDR scene D3D12/Vulkan, HDR material Vulkan and shader sync PASS, total six distinct focused tests pass across batches. 130 registered, not full sweep. Experimental adaptive mode opt-in, no interactive approval or general performance claim. Next broaden regression and compare exterior showcase performance.

## How to read this experiment

Validate the residual bound against the full march for each lighting and density preset before enabling early exit. See the [weather implementation](../engine/black_horizon_weather_environment.cpp) and [renderer](../engine/renderer.cpp) for the current paths. Historical timings apply only to the configuration recorded above.
