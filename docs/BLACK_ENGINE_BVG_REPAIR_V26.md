# BVG renderer repair V26 - 2026-12-03

## Workload localization and narrow shell
Independent FP64 reconstruction of current fallback receivers, original subcell certificates, candidate lists, receiver normal bias and shell eligibility. Counts are upper bounds for cached leaf visits, not hardware counters or actual triangle tests. Original GIW8 19,364,984 bytes, 97,111 BVH nodes, 196,608 cell/probe pairs, 602 full-BVH sentinel entries; 557 unknown sentinel entries. 21,147 unknown pairs have empty original lists, but none of those empty unknown pairs are active in the three audited archived views.

Added optional --fallback-shell on/reference to reuse the existing BGV1 6..8.8mm shell extension without changing source GIW8 or chart fingerprints. Runtime generates clear certificates from empty lists and allows specialized shell lists only when all eight original lists are bounded, preserving shared traversal budgets. Close 720p same-shader reference/on all four outputs exact and exact to V25; resolve median 4.404672 -> 4.424528ms. CPU candidate upper-bound reduction only .029/.044/.030% for close/side/main1080. Not promoted. Initial native launches deferred by strict preflight (65.38C; later 61.45C/61% utilization).

## Fine receiver cell cache
BFR1 extension trained on archived main 1080p workload only. Top 512 eligible cell/probe pairs account for 54.13% of cached candidate upper bound. Eight half-size children per original subcell; retain conservative swept triangle AABB tests with original normal-bias, numeric and edge padding, sorted source leaf subsets. 510 pairs meet >=10% mean child reduction, 125586 leaf entries, 1321448 bytes (1.26MiB). Runtime validator enforces exact source fingerprint, canonical mapping, offsets, bounded cells and sorted subsets. No full-BVH sentinel replacements (shared traversal-budget semantics retained). Separate shader optional --fallback-fine on/reference uses uniform switch; source geometry, GIW8 and chart bytes untouched.

FP64 independent segment oracle checks every selected child at eight padded corners and eight deterministic interior points: 65280 segments, 37816 blocked, zero mismatches. This compares original and refined candidate triangle sets, not independent source scene visibility or universal FP32 guarantees.

| Archived workload | cached leaf upper bound before | after | reduction | full-BVH unknown rays unchanged |
|---|---:|---:|---:|---:|
| main 1080p (selection view) |35928281|27321177|23.956%|76251|
| side 720p |12443361|9689101|22.134%|16025|
| close 720p |19263934|15514033|19.466%|see report|

## Native equivalence and timing
Four native same-binary paired comparisons preserve all four output buffers (opaque HDR, forward, display and glass HDR) bit-exactly, and ten input buffers exact. Camera differs only GI policy scalar 3->1 (same shading except candidate selection). Three of four also exact to archived previous shader. Side 720p older shader comparison fails strict byte gate: 16243 opaque HDR pixels / 16063 glass HDR pixels differ, maximum absolute 4.7683716e-7, none above 1e-4; display and forward exact. Same-binary equivalence exact. Retained strict failure; do not claim proven cause of cross-shader arithmetic difference.

| Native view | resolve reference ms | resolve fine ms | summed pass median reference ms | fine ms | archived original ms |
|---|---:|---:|---:|---:|---:|
| main 1080p |7.353024|7.299200|11.524320|11.491568|10.914112|
| main 720p |4.889152|5.137440|8.170640|8.418928|7.393376|
| side 720p |4.017184|3.943664|7.047296|6.971152|6.725408|
| close 720p |5.016832|4.972544|8.385536|8.348832|7.792240|

Frames 24..71, same GPU pass accounting as BVG, not gameplay wall time. Main1080 p99 12.094864->13.751468ms, 720p main median worsens; all four fine candidate summed medians worse than archived original. Single pairs, not randomized repeated clock-controlled benchmarks. Peak fine test sampled GPU 67.93C. No default promotion. Native captures are capture-only; full BVG gates not rerun. No new 1080p side/close captures. No new physical transport claim, no dynamic geometry or non-Vulkan qualification.

## Tooling
New fallback-workload, fallback-compare, fallback-refinement-oracle commands, BFR1 baker, shell/refinement runtime validators and two generated shader variants. 90 default standalone tests and 32 selected CTests passed. Native synthetic ABI tests check invalid fingerprint, mapping, subsets, and budget constraints. Release build, SPIR-V validation, git diff --check pass; existing MSBuild temp-directory and CRLF warnings. No threshold relaxation, commit/push or default changes.

Evidence under artifacts/visual_guardian: v26_shell_workload_*, v26_heavy_rays_*, v26_fine_workload_*, v26_refinement_oracle.json, v26_shell_close_720p_{reference,on}, v26_shell_close_comparison.json, v26_fine_{main,side,close}_*_{reference,on,comparison.json}, v26_fallback_performance_summary.json. BFR1 field/report under artifacts/project-horizon/analysis/gi_quality_v31_operations_repaired/fallback_refinement.{field,json}. Checkpoints artifacts/bvg_v26_fallback_{shell,refinement}_checkpoint.

Next: instrument actual full-BVH and cached traversal counts, quantify budget exhaustion and divergence, investigate conservative acceleration of sentinel entries only where original budget semantics can be proven, and compare repeated benchmark pairs. Prior V24 shading remains preferable.
