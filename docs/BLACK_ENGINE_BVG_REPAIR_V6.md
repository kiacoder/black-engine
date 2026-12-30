# BVG repair V6 - stable receiver-plane reconstruction and strict repeatability
2026-12-02. Experimental Station 04 Vulkan capture; no production promotion.

## Diagnosis
Previous V5 GI-zero oracle mismatch (750,560) at 1080p: depth-matched graphite.glb instance 141, triangle 699. CPU reconstruction demonstrated that neighboring quad normal estimates change light 8 visibility from 1 to 0.085191. Fine-derivative-only experiment failed to fix the exact mismatch. Further FP32 reconstruction reproduced the low visibility even with the intended row/column pairing: the FP64 plane distance -0.000294013 was just below the old grazing threshold 0.000297156, while FP32 absolute-world subtraction gave -0.000548395, above threshold. This confirms numerical sensitivity of the discontinuous receiver-plane correction; precise cause of historical HDR hash alternation is not independently isolated.

## Implemented
- Explicit partner depth texels and analytical rational depth differences, using each pixel's quad parity; avoid subtracting two large absolute world positions. Capture fixture has even dimensions. Retain depth-discontinuity guard and zero-normal fallback.
- Bounded receiver-plane shadow gradient: denominator magnitude floor 1e-3*max(length(q),1e-4); smoothstep fade within the near-parallel band, existing tap clamp/bias retained. Same local visibility model in deferred and reflected shaders. This is a revised shadow approximation, not identical old shading. Independent CPU oracle updated to evaluate the new correction using separate FP64 world reconstruction; original .003 tolerance retained.
- Two standalone mathematical tests: 20,000 parity-specific depth differences against FP64 analytical reconstruction; nearly grazing receiver visibility with finite regularized slope. Added BVG-TMP-004 strict SHA-256 fixed-pose repeatability for static non-stochastic fixture, with grouped frame hashes in report, and unit test for subtle byte change.
- Shader source and generated SPIR-V synchronized. Fine-only source backup and original source/oracle retained in artifacts/bvg_v6_derivative_checkpoint.

## Native results
Independent GI-zero oracle, v6_stable_oracle_1080p.json: 2,073,600 samples, 2,073,073 unambiguous, 527 excluded, zero mismatches; max scaled error .00059293855, p99.9 .0000602761. Previous max .155527139. Fine-only comparison had same old mismatch. Corrected model passes without changing the existing tolerance.
| Capture | Gate with new strict check (replay where applicable) | Sum of pass medians ms | p99 ms | pacing |
|---|---:|---:|---:|---:|
| v6_stable_720p selective | 61/61 | 8.228592 | 9.104355 | 1.103344 |
| v6_stable_1080p selective | 61/64 | 11.991872 | 39.679454 | 3.308982 |
| v6_stable_full_1080p | 60/63 before strict check | 11.965200 | 20.396013 | 1.705099 |

Both corrected selective captures show one fixed-pose HDR hash across eight frames; strict replay passes at both resolutions. Old V5 selective 1080p strict replay fails with two excess hash groups (HDR and display). Same executable matched full/selective 1080p captures: all 99 raw files byte-identical; no missing files, verifier PASS. Prior V5 comparison had 18 differing raw files. Copy volume 3,450,470,400 -> 1,161,216,000 bytes; motion copy median 16.466192 -> 5.950288 ms, fixed-pose 32.771584 -> 7.559648 ms. Repeatability qualified for this tested fixture/pair, not all scenes or backends.
Visual/optical/reference/temporal/motion/scale checks pass. Relative to V5 selective reference, 720p display changes 7 pixels (1 >8 codes; maximum 37); 1080p changes 19 pixels (2 >8 codes; maximum 29). A small number of localized lighting changes exceed .003 scaled HDR delta (5 at 720p, 6 at 1080p). The new shadow model intentionally changes some pixels; visual thresholds unchanged. No depth differences; actual 1080p filmic image inspected. 720p peak 73.24C, 1080p selective peak 75.39C. Measurements are summed GPU pass costs, not end-to-end FPS or repeatable controlled timing estimates.
17 CPU checker unit cases, 16 standalone unit cases and 19 selected CTests passed. Native strict replays completed. No commit/push. Existing build/line-ending warnings remain.

## Remaining
1080p median, p99 and pacing fail. Investigate diagnostic transfer scheduling/overlap and reduce GI costs without quality degradation. Exact geometry intersection auditing remains incomplete. Source distribution not repackaged in this iteration. No universal rendering correctness claim.
Evidence: artifacts/visual_guardian/v6_* and v5_strict_replay_1080p.

## Reconcile replay and capture counts

The saved selective capture reports contain 60/60 at 720p and 60/63 at 1080p. The separate strict replays add one passing repeatability check, giving 61/61 and 61/64. The three 1080p failures therefore remain. The local pair summary lists 99 files with no differences, and the oracle accounts for 2,073,073 classified + 527 excluded samples = 2,073,600. Zero mismatches applies only to the classified set.
