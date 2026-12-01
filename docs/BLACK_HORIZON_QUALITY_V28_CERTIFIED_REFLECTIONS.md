# Black Horizon v28: tight-cache reflections and certificate experiment

The tight static candidate cache now supports geometry-aware local reflections, with the original reflection triangle colors merged only after matching geometry and irradiance. Existing shader binaries are unchanged. Added optional certificate-promotion packer: only unknown queries with empty conservative leaf lists become clear; blocked certificates are unchanged. All 21,991 changes checked against the list table. Fully certified subcells increase from 6,332 to 13,053, without extra field storage. Edge receivers still take the original conservative path.

Native Release build and 13 candidate field tests passed. Certified GI and certified combined reflection captures at 1080p are pixel-identical to their v27 reference images. Combined capture visually inspected. Static Vulkan only. Dynamic geometry, DX12, penumbra combinations and full TAA remain unqualified.

## Paired 720p GPU timings (48 frames per run)

| Experiment | Pair | Baseline median ms | Candidate median ms | Baseline p95 ms | Candidate p95 ms |
|---|---:|---:|---:|---:|---:|
| Certificate promotion, GI | 1 | 13.662 | 14.052 | 18.162 | 18.436 |
| Certificate promotion, GI | 2 | 13.675 | 13.839 | 18.308 | 18.823 |
| Certificate promotion, GI + reflections | 1 | 20.518 | 20.537 | 20.772 | 21.005 |
| Extended vs tight cache, GI + reflections | 1 | 21.649 | 20.497 | 22.049 | 20.787 |
| Extended vs tight cache, GI + reflections | 2 | 21.693 | 20.673 | 22.098 | 21.111 |

Certificate promotion did not improve GPU time; retain only as an experimental flag, not a recommended performance setting. Tight-cache reflections improved both medians and p95 relative to extended-cache reflections with unchanged shaders. Remains opt-in. Actual displayed FPS not measured. Next architecture milestone is separating expensive lighting from full-resolution shading, not further certificate micro-optimizations. No commit/push. Checkpoint: analysis/gi_quality_v28_checkpoint. Captures: cinematics/gi_quality_v28_certified and gi_quality_v28_combined.
