# BVG renderer repair V13 - 2026-12-03

Experimental far-page receiver-plane policies; V12 remains the preferred experimental reference. No baseline promotion.

## Diagnosis
Independent FP64 source-triangle normal/atlas replay matched 24/24 archived 720p far-only receiver samples at an explicit 1cm depth tolerance. All 24 geometric slope estimates exceed V12's normalized 0.000059024 limit. Replay without correction agrees with native visibility within 0.535 RGB8 codes. Twenty clear center rays: mean visibility 0.56098 native, 0.65570 capped plane, 0.94378 infinite plane. Four blocked center rays: 0.09118 native, 0.09145 plane. Infinite plane extrapolation is not an independent filtered visibility ground truth; terrain curvature, geometry edges and penumbrae remain relevant.

## Implemented
- New standalone BVG far-receiver-audit module, CLI and packaged tests. Checks manifest/atlas identity and sampled coordinates, reports matched source geometry, gradients, bounded/unbounded replay and input hashes. Three synthetic tests cover slope sign, sloped plane, blocker and page border.
- Optional --far-plane (--bvg-far-plane) extends only far-page normalized gradient/correction cap from 0.12m to 2m of projected depth; constant depth bias unchanged. Requires intermediate far page and receiver bias. Existing near policy unchanged.
- Optional --far-plane-coherent (--bvg-far-plane-coherent) requires far-plane, searches four local depth quadrants for <=3 D32 depth-code closure residual, bounded distance variation, finite nonsingular projected gradient and cap. Stable rational depth difference avoids subtraction of absolute world positions. Main visibility only; reflected path uses existing analytic normal with expanded cap. No claim of production geometry identity from depth closure alone.

## Native Vulkan 720p
| Metric | V12 | Expanded cap | Coherent quad |
|---|---:|---:|---:|
| Clear sample mean visibility | .56098 | .85490 | .87725 |
| Clear sample plane MAE (RGB8 codes) |97.6145|22.6786|16.9786|
| Blocked sample mean |.09118|.09118|.09118|
| Near visibility changes |0|0|0|
| Far visibility changes |0|3629|3831|
| Median summed GPU ms |7.322176|7.748736|7.389376|
| p99 summed GPU ms |7.816552|8.271527|10.943085|
| Bright ridge candidates |1402|1460|1469|
| Dark ridge candidates |2520|2597|2612|
| Sharp boundary candidates |7131|7356|7373|
| Chromatic candidates |10|10|10|
| Contact inversion candidates |1211|1294|1306|
| Spike candidates |49|49|50|
| Underlit candidates |7|7|7|

Eight input buffers byte-identical across all three captures. Both experimental paths preserve all sampled blocked values and all near-page visibility bytes. Expanded-cap run 61/68, coherent run 60/68; V12 final replay 61/68 (original pre-final report 59/66). Coherent p99 fails, review masks worsen. No thresholds weakened. Single-run summed timings, not end-to-end FPS. Peak sampled temperature 57.92C / 71.32C respectively. Changed-pixel audit sampled only three increased and three decreased spatial bins: infinite-plane MAE 102->11 and 35.09->4.14 codes; not exhaustive.

Release build passed both candidates; shader regeneration and SPIR-V validation/check passed. BVG standalone selftest 18+19+11+3=51 tests passed. No 1080p V13 capture or fresh full native CTest sweep. Existing MSBuild temporary-directory warning persists. No commit/push. Baseline V12 remains selected; both V13 candidates retained behind explicit flags for diagnosis.

Evidence: artifacts/visual_guardian/v13_far_receiver_plane_audit.json, v13_far_plane_720p, v13_coherent_far_plane_720p, v13_far_plane_changed_samples.json, v13_candidate_comparison.json. Pre-edit checkpoints artifacts/bvg_v13_far_plane_checkpoint and artifacts/bvg_v13_coherent_checkpoint.

Next: classify remaining far-page review masks using independent per-tap surface/caster geometry, avoid over-extrapolation at terrain triangle boundaries; then indoor contact-light transport and 1080p budget. Do not equate brighter terrain with a universally correct shadow.
