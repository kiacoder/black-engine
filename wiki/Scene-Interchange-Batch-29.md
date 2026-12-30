# Batch 29: cooked character and PBR skinning latency

2026-12-23 | Source-free real animation profiling, shared frame benchmark contract.

## Implementation
- `black_character_player <asset.bchar> --profile-frames 100..2000` measures SampleDeformed on the first clip (including a synthetic static clip when present), no hashing in the timed interval. Every output is checked for finite mesh streams and unchanged vertex count after timing; no asset modifications.
- `black_skin_preview --asset <asset.bchar> --vulkan|--d3d12 --pbr --cpu-skin|--gpu-skin --profile-frames 100..2000` measures CPU pose evaluation, CPU draw wall time (includes CPU deformation in CPU-skin lane or GPU-pose submission in resident lane), their total, and renderer Frame-scope GPU time.
- New profiling mode excludes verification readback, transitions, editor changes, capture and non-PBR modes. Existing --benchmark and --verify behavior retained. Frame counters validated and complete GPU submission receipt required for success.
- Shared frame_benchmark.h bounds iteration count and implements nearest-rank percentiles. Real portable CI test generates a known cache and cooked character, runs three valid profiles, rejects 13 invalid command combinations/counts, checks byte-identical source-free assets and repeats ordinary playback. Two synthetic validator contract tests cover incorrect/missing count and malformed percentile ordering.

## Measurement method
Tests use the already-qualified immutable Batch 27 cooked assets rather than reimporting raw files. Intel Core i9-14900HX, RTX 4060 Laptop GPU on Windows; Ubuntu WSL GCC CPU only. MSVC Release/static CRT and WSL GCC Release. Each measured run has 30 warmup iterations and 180 measured iterations. Percentiles use nearest rank (ceil(q*n)); max and counts are retained in the machine proof. Native render timing is the hidden 960x640 diagnostic, no vsync, no screenshot reads, no sleep and no presentation-FPS claim. CPU stage and render-call timing uses a monotonic wall clock. GPU values are completed renderer Frame-scope timestamps, not the entire GPU pipeline or motion-to-photon latency; queued upload, external work, presentation, and CPU scheduling are not silently included. Each unique submission serial must be present in the measured window; all 180 timestamps are present in each published graphics row. No unsupported backend fabricates times.

### CPU-only deformation Windows

| Case | CPU p50 / p99 (ms) | GPU frame-scope p50 / p99 (ms) |
| --- | ---: | ---: |
| cpu-character-blender-shape-rig | 0.002 / 0.002 | N/A |
| cpu-character-usd-mixed-indexed | 0.145 / 0.358 | N/A |
| cpu-character-warehouse-blender | 0.962 / 2.487 | N/A |

### Ubuntu WSL CPU

| Case | CPU p50 / p99 (ms) | GPU frame-scope p50 / p99 (ms) |
| --- | ---: | ---: |
| cpu-character-blender-shape-rig | 0.001 / 0.001 | N/A |
| cpu-character-usd-mixed-indexed | 0.137 / 0.255 | N/A |
| cpu-character-warehouse-blender | 0.142 / 0.535 | N/A |

### Native PBR render Windows

| Case | CPU p50 / p99 (ms) | GPU frame-scope p50 / p99 (ms) |
| --- | ---: | ---: |
| vulkan-cpu-skin-blender-shape-rig | 0.468 / 3.853 | 0.124 / 0.177 |
| vulkan-gpu-skin-blender-shape-rig | 0.463 / 3.993 | 0.127 / 0.185 |
| d3d12-cpu-skin-blender-shape-rig | 0.305 / 3.274 | 0.099 / 0.117 |
| d3d12-gpu-skin-blender-shape-rig | 0.384 / 1.624 | 0.132 / 0.150 |
| vulkan-cpu-skin-usd-mixed-indexed | 0.473 / 4.040 | 0.110 / 0.169 |
| vulkan-gpu-skin-usd-mixed-indexed | 0.452 / 3.692 | 0.139 / 0.199 |
| d3d12-cpu-skin-usd-mixed-indexed | 0.611 / 2.533 | 0.091 / 0.113 |
| d3d12-gpu-skin-usd-mixed-indexed | 0.414 / 3.019 | 0.154 / 0.172 |
| vulkan-cpu-skin-warehouse-blender | 10.592 / 22.645 | 0.205 / 0.523 |
| vulkan-gpu-skin-warehouse-blender | 0.779 / 3.960 | 0.640 / 0.923 |
| d3d12-cpu-skin-warehouse-blender | 10.556 / 21.421 | 0.205 / 0.479 |
| d3d12-gpu-skin-warehouse-blender | 0.572 / 2.728 | 0.404 / 0.649 |

The 36-part warehouse Blender stress asset provides an instructive comparison. Vulkan CPU skin p50 10.592 ms / p99 22.645 ms; resident GPU skin p50 0.779 ms / p99 3.960 ms. D3D12 CPU skin p50 10.556 ms / p99 21.421 ms; resident GPU skin p50 0.572 ms / p99 2.728 ms. GPU Frame-scope costs increase in resident mode; CPU wall time and GPU duration are not interchangeable. This is measured in a bounded preview, not production gameplay.

## Regressions and release status
31/31 Windows qualification cases (27 timing runs, 4 expected refusals) and 11/11 Ubuntu WSL cases (9 timing runs, 2 expected refusals). 3/3 selected native CPU regression suites on each OS, plus portable profile contract checks on both OS. Two additional Windows forced-restage timing runs, 20 hardware timing runs total with 180/180 unique frame timestamps each (3600 GPU observations); 4 additional real 100-frame post-hardening checks pass on Vulkan/D3D12. Actual Blender shape+rig render proof on both APIs compares all six images against Batch 27; byte identical. Together 42/42 cache+character images identical. Previous exact Batch 26-27 hosted runs 51380430220, 51380430294, 51380430424 all succeeded. Current exact revision hosted CI pending.

Run tools/qualify_scene_latency.py <runtime-dir> <extracted-assets-dir> <new-output-dir> --frames 180. [Machine proof](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_28_29_PROOF.json). CI uses tests/scene_latency_contract_tests.py for functional boundaries, not timing thresholds on uncontrolled hosted hardware.

BAP-F004, F005, F006 stay open. Performance now has repeatable p50/p99 baseline evidence on the available hardware; no formal real-time budget or broad workloads/peak process memory/persistent clean-machine deployment, physical Linux Vulkan, strict Windows/Blender source containment or full schema breadth sign-off.

## Reading the machine evidence

Match the platform and case name in the [latency report](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_28_29_PROOF.json). The portable CPU column uses `cpu_deform`. The native columns use `cpu_total` and `gpu_timestamp`. At 180 observations, nearest-rank p50 and p99 select the 90th and 179th sorted samples. The report retains summary statistics, so the table can be checked against the report without claiming to have recomputed percentiles from raw frames.

The shared Batch 28–29 report records 42 matching image hash pairs against Batch 27. Equality of those recorded digests is separate from the timing checks and from a fresh render.
