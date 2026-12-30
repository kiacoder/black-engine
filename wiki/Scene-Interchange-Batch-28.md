# Batch 28: native geometry cache playback latency

2026-12-23 | G-05 measured evidence, not final production sign-off.

## Implementation and regression
- Portable `black_geometry_cache benchmark <asset.bgcache> <100..2000> [--stream]` measures SampleFrame only, load separately, validates part counts and prints total vertices plus streaming peak encoded buffer. It does not claim whole-process peak memory.
- Native `black_geometry_cache_preview <asset.bgcache> --vulkan|--d3d12 --stream --benchmark <100..2000>` measures staging, render-call, and total per iteration independently. Like interactive playback, unchanged authored frame indices retain the scene; --benchmark-restage is an explicit forced rebuild stress workload, not actual static playback.
- Initial collector used latest timestamp only: actual Vulkan warehouse Alembic returned 155/180 distinct GPU samples. Fixed by consuming *all* completed renderer Frame-scope timestamps and deduplicating by observed submission serial. Warmup and drain submissions are filtered out. Insufficient coverage refuses a benchmark PASS; after fix all final measured rows have exact counts.
- CLI rejects conflicting capture/benchmark modes and invalid sample counts before rendering or writing.
- Real authored visibility playback still passes 17 checkpoints with visible-empty-visible and independent floor-only match on both backends; all 36 corresponding images byte-identical to Batch 27 (18 including floor-only per backend).

## Measurement method
Tests use the already-qualified immutable Batch 27 cooked assets rather than reimporting raw files. Intel Core i9-14900HX, RTX 4060 Laptop GPU on Windows; Ubuntu WSL GCC CPU only. MSVC Release/static CRT and WSL GCC Release. Each measured run has 30 warmup iterations and 180 measured iterations. Percentiles use nearest rank (ceil(q*n)); max and counts are retained in the machine proof. Native render timing is the hidden 960x640 diagnostic, no vsync, no screenshot reads, no sleep and no presentation-FPS claim. CPU stage and render-call timing uses a monotonic wall clock. GPU values are completed renderer Frame-scope timestamps, not the entire GPU pipeline or motion-to-photon latency; queued upload, external work, presentation, and CPU scheduling are not silently included. Each unique submission serial must be present in the measured window; all 180 timestamps are present in each published graphics row. No unsupported backend fabricates times.

## CPU cache decoding (eager and streaming)

The first table is Windows. The second is Ubuntu under WSL. The WSL visibility fixture uses extra decimal places because its 0.000388 ms median would round to 0.000 ms. This corresponds to **0.388 microseconds** for the measured sampling operation alone.

### Windows CPU

| Case | CPU p50 / p99 (ms) | GPU frame-scope p50 / p99 (ms) |
| --- | ---: | ---: |
| cpu-cache-alembic-visibility-sdk-eager | 0.003 / 0.005 | N/A |
| cpu-cache-alembic-visibility-sdk-stream | 0.005 / 0.017 | N/A |
| cpu-cache-warehouse-usd-eager | 5.320 / 17.939 | N/A |
| cpu-cache-warehouse-usd-stream | 4.942 / 17.158 | N/A |
| cpu-cache-warehouse-alembic-eager | 4.793 / 15.821 | N/A |
| cpu-cache-warehouse-alembic-stream | 4.958 / 19.853 | N/A |

### Ubuntu WSL CPU

| Case | CPU p50 / p99 (ms) | GPU frame-scope p50 / p99 (ms) |
| --- | ---: | ---: |
| cpu-cache-alembic-visibility-sdk-eager | 0.000388 / 0.000769 | N/A |
| cpu-cache-alembic-visibility-sdk-stream | 0.149 / 0.464 | N/A |
| cpu-cache-warehouse-usd-eager | 5.076 / 5.879 | N/A |
| cpu-cache-warehouse-usd-stream | 5.169 / 6.527 | N/A |
| cpu-cache-warehouse-alembic-eager | 4.991 / 6.211 | N/A |
| cpu-cache-warehouse-alembic-stream | 4.930 / 5.881 | N/A |

## Native Windows view

| Case | CPU p50 / p99 (ms) | GPU frame-scope p50 / p99 (ms) |
| --- | ---: | ---: |
| vulkan-cache-alembic-visibility-sdk | 1.480 / 2.947 | 0.098 / 0.155 |
| d3d12-cache-alembic-visibility-sdk | 1.706 / 3.789 | 0.099 / 0.120 |
| vulkan-cache-warehouse-usd | 0.438 / 4.164 | 0.111 / 0.171 |
| d3d12-cache-warehouse-usd | 0.365 / 4.068 | 0.103 / 0.122 |
| vulkan-cache-warehouse-alembic | 0.421 / 3.883 | 0.110 / 0.157 |
| d3d12-cache-warehouse-alembic | 0.360 / 3.652 | 0.101 / 0.123 |

### Forced warehouse USD rebuild comparison

| Case | CPU p50 / p99 (ms) | GPU frame-scope p50 / p99 (ms) |
| --- | ---: | ---: |
| vulkan-warehouse-usd-forced | 47.265 / 77.989 | 0.212 / 0.610 |
| d3d12-warehouse-usd-forced | 65.444 / 124.013 | 0.341 / 1.568 |

Warehouse USD has a single authored frame. Retained playback p50 ~0.44 ms Vulkan and ~0.37 ms D3D12 versus deliberately rebuilding and uploading the same frame at ~47.27 ms and ~65.44 ms. This differentiates two workloads; **not** a claim of a 100x improvement to normal game frame rate or of an optimization applied to the already retaining interactive path. These observations are from a developer laptop, not an isolated performance lab; the D3D12 forced stress run overlapped part of a build. No controlled speedup ratio is claimed. The rebuilding lane identifies real CPU/scene-upload cost to address for large changing-topology animation.

## Reproduction
Use tools/qualify_scene_latency.py <runtime-dir> <Batch27-extracted-assets-dir> <new-output-dir> --frames 180. Native GPU counters must match all measured submissions. For stress use the preview command plus --benchmark-restage. Asset content digests are unchanged. The proof includes p50/p99/max and GPU sample counts. [Machine receipt](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_28_29_PROOF.json).

No claim of arbitrary USD, Blender, or ABC semantics; no physical Linux GPU, independent clean machine, memory budget or hardware-target sign-off. G-05 now has real timing evidence for a bounded diagnostic workload.

## Reading the machine evidence

Match the platform and case name in the [latency report](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_28_29_PROOF.json). The portable CPU column uses `cpu_sample`. The native columns use `cpu_total` and `gpu_timestamp`. At 180 observations, nearest-rank p50 and p99 select the 90th and 179th sorted samples. The report retains summary statistics, so the table can be checked against the report without claiming to have recomputed percentiles from raw frames.

The shared Batch 28–29 report records 42 matching image hash pairs against Batch 27. Equality of those recorded digests is separate from the timing checks and from a fresh render.
