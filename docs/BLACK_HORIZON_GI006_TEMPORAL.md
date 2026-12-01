# GI006 H - v0.95 temporal GI publication

Opt-in nativeGiLiveBlendFramesV1 (0 off, 2..32 frames, requires optimized live snapshot). Manifest C/D fixed optimized GI + 16-frame smoothstep. New GPU history and display buffers, each 1,803,012 bytes; immutable 12-byte configs per intermediate step. Interpolate linear radiance, preserve target metadata, clamp to endpoints; differing flags take target sample directly (trusted fixed geometry has equal flags). Exact final copy, chart header and 576-byte shadow prefix preserved. On new revision, copy displayed table to history and restart from actual displayed lighting. Both candidate slots remain governed by existing FIFO/fences. State advances only on successful submission. Queue ordering handles in-flight history/display reads and writes. Recreated combined buffer receives current display. No extra CPU table readback in renderer. Scope marks blend as special, so marginal estimator excludes blend from per-batch cost. Frame-count based, not elapsed-time based; full quality unchanged. New GLSL/HLSL shader and compile/check tool, registered in precompiled Vulkan lookup; SPIR-V validated 3272 bytes.

## Validation
Release GI oracle, renderer/manifest, Vulkan RHI rebuilt. Both full-table GPU tests pass: 67 intermediate tables each, 2 mid-blend retargets each, final table bit-identical, bounds and smoothstep error checked across all samples; actual combined buffer recreation every 7 frames in test. Existing 6 adaptive and 6 fixed oracle scenarios exact. Native 288 frames, four scenarios both APIs; first publication frame18/34 single/rapid, blend ends33/49; stable prior and final ranges, >=8 unique intermediate distances with monotonic convergence. VK final exact vs v91, DX known 2 pixels +/-1. Inspected reduced Vulkan and DX single-edit comparison screenshots via base64 transfer; no obvious visual regression. Shader generation/check and git diff check passed.

## 720p native no-readback timing (one run each)
128 measured frames per track; 16 transition frames; 2,579,954 triangles, 136 lit draws, 26,067 clusters. Fixed batch publication latency 19 frames in all tracks; blend adds 15 submitted frame intervals from first publication to exact final display.
|API|Mode|GPU build median/p95/max ms|GPU blend frame median/p95/max ms|GI scope blend median/p95/max ms|
|---|---|---|---|---|
|VK|C|5.131/6.282/6.492|4.339/5.168/5.179|0.065/0.259/0.388|
|VK|D|5.903/6.072/6.209|3.615/3.646/3.647|0.052/0.073/0.083|
|DX|C|5.327/5.443/5.519|4.233/4.264/4.274|0.038/0.042/0.048|
|DX|D|5.365/5.500/6.161|3.337/4.084/4.219|0.033/0.038/0.045|

All 512 measured GPU frames below 8.33ms in these four tracks; CPU spikes remain (10 building, 1 published across all four tracks). Not a sustained120 FPS or whole-scene guarantee. No default promotion or commit/push. Artifacts cinematics/v95_gi_temporal, analysis/v95_gi_temporal_bench. Next moving point lights on trusted static geometry: keep receiver visibility mask, recompute transport with validated changed position/radius/color, revalidate regional light identities and invalidation; dynamic geometry separately. Multi-bounce/full-scene transport outstanding.

