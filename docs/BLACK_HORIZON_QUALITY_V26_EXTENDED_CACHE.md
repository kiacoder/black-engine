# Black Horizon v26: extended candidate cache

Configurable conservative leaf-list cap (64, 128 or 256); the v25 cache remains the default. The opt-in 256-leaf field retains original geometry, irradiance, certificates, exact leaf intersection tests and BVH fallback. Existing shader binaries are unchanged. Static Vulkan only; the extended field does not yet support local reflections or penumbra.

Fallbacks: 1905 -> 352; uncertain queries cached: 79867/80204. Extra storage vs v25: 662256 bytes. CPU oracle: 20000 sampled rays, 45101 intersected leaves, no missing leaves. The native 1080p output matches v25 exactly and was visually inspected.

New standalone CTest validates 13 synthetic field cases including invalid offsets, leaf IDs, budgets, counts, masks, duplicate leaves, truncated lists and unreferenced data. Release build passed.

## Paired timings

| Resolution | Pair | v25 median ms | v26 median ms | v25 p95 ms | v26 p95 ms |
|---|---:|---:|---:|---:|---:|
| 720p | 1 | 15.758 | 14.848 | 16.389 | 20.281 |
| 720p | 2 | 16.559 | 15.397 | 17.767 | 16.233 |
| 1080p | 1 | 25.660 | 23.828 | 27.428 | 25.235 |

48 measured frames per run. Median improved in all pairs, but 720p first-pair tail latency regressed and temperature varied. Keep opt-in pending more validation. No display FPS or 120Hz qualification claimed. Existing visual defects remain. Source checkpoint: analysis/gi_quality_v26_checkpoint. Capture: cinematics/gi_quality_v26_extended/1080p.png. No commit/push.
