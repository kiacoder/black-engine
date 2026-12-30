# Black Horizon quality v18 (2026-12-01)

- GI: retain proof-backed light when individual visibility traversal exhausts its shared budget. Unresolved rays contribute no radiance and their weights prevent normalization amplification. No increase to the validated 8192 limit.
- Optional filmic HDR composite: ACES-inspired rational fit, explicit sRGB transfer, existing edge-aware spatial AA. Not full ACES, TAA, automatic exposure or bloom. Exposure 0.6 was too bright for the demo; 0.18 is the tuned experimental capture setting. Legacy rendering remains available.
- Four numerical tests passed, including 10,000 random visibility combinations. Eight GI variants synchronized, Vulkan SPIR-V validated, filmic HLSL compiled, Release build and GI atlas GPU suite passed.
- Static 1080p Vulkan GI render at the normal budget exactly matches v17. Reduced-budget 64 test showed no benefit. 360p paired sweep below uses the same scene and saved previous executable.

| Budget | Previous MAE vs full budget | New MAE | Pixels changed between previous and new images |
|---|---:|---:|---:|
| 256 | 28.2989 | 18.0189 | 183607 |
| 1024 | 1.9993 | 0.6971 | 27659 |
| 4096 | 0.0000 | 0.0000 | 0 |

The normal-budget image still shows ceiling artifacts, so traversal exhaustion is not established as their cause. DX12 full scene runtime and performance unqualified. The filmic mode is opt-in. Saved prior sources and binary under analysis/gi_quality_v18_rendering_checkpoint. No commit/push.

## Selected roadmap

1. GI: diagnose discontinuities at full budget and add multi-angle dynamic scene qualification.
2. Reflections: current atmosphere cubemap lacks interior scene radiance. Implement geometry-aware reflected rays or local scene capture with parallax correction, roughness and conservative fallback.
3. TAA: existing sky-only history is not scene TAA. Add jitter, motion vectors, depth validation, history rejection and temporal reconstruction.
4. Shadows: contact occlusion and variable penumbra; validate against multiple receiver/caster distances.
5. PBR: material response calibration and texture/normal filtering; preserve physical dielectric/metal separation.
6. Post: filmic candidate implemented; bloom, exposure metering and grading remain.
7. Scene: overhaul after rendering foundations, preserve current scene as regression baseline.

## Image cross-check

In the local `gi_quality_v18_budget_sweep` captures, MAE averages absolute RGB channel differences against the full-budget reference. The last column instead counts pixels where any RGB channel changed between builds. At budgets 256 and 1024, the new images still differ from the reference at **217,632 and 25,917 pixels** respectively. At 4096 both match. This distinction matters when comparing artifacts across budgets.
