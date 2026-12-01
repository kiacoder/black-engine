# World GI v11 validation checkpoint (2026-12-01)

Candidate: GLSL stable three-comparator tetrahedral selection; HLSL original six-way tree. GIW5 compact transport remains the reference path.

All ten 360p final RGBA captures are pixel-identical to GIW9 across Vulkan and DX12, including static, exact/certified, live publication and lighting edits. Source generator and compiled SPIR-V synchronization checks passed. The new tools/compare_gi_world_captures.py rejects missing captures and single-pixel changes.

## Runtime measurements

48 measured frames per configuration; static camera; GPU frame median in ms.

| API/resolution | GIW9 | GIW11 | GIW11 no GI | GIW11 p95 |
|---|---:|---:|---:|---:|
| vulkan 720p | 12.608 | 19.116 | 3.510 | 22.641 |
| vulkan 1080p | 23.325 | 23.055 | 7.724 | 23.117 |
| d3d12 720p | 16.039 | 17.455 | 4.051 | 17.863 |
| d3d12 1080p | 30.596 | 32.500 | 7.304 | 33.087 |

GIW11 is correctness-qualified for these captures, not performance-qualified. Every GI-enabled frame in the measured mode 2 cases exceeded 8.333 ms. No-GI baselines varied across runs; repeat controlled paired A/B before selecting a backend variant. GIW9 is the performance reference; do not claim a speedup or a production promotion.

Diagnostic GIW6 unknown-as-visible shortcut failed visual verification (33,834 differing Vulkan pixels, maximum channel delta 126). The historical perf_fast runner omitted its required environment flag, so its numbers do not measure that shortcut. Corrected tools/benchmark_gi_world_fast.py now explicitly enables the flag for mode 2 and writes to perf_fast_flagged. It remains diagnostic only; no new approximation performance claimed.

Next: exact per-ray traversal optimization and per-pass GPU timestamps; then paired thermal-controlled benchmarks and moving-geometry regression. Avoid reducing resolution or treating uncertain visibility as clear. No commit/push performed.
