# BVG repair V5 - zero-contribution local lights and selective diagnostic readback
2026-12-02. Experimental Station 04 Vulkan capture only.

## Completed
- Legacy native two-target geometry buffer GPU test passed after V4 RHI changes: 12 ring cycles; mixed formats, depth, sampled resolve, clear, graph barriers, fence reuse and timestamps. Evidence artifacts/visual_guardian/v5_legacy_mrt.log.
- GI resolve and lit planar shaders now reject downward-facing local lights with nonpositive emitter-to-receiver angular contribution before BRDF and atlas lookup. This is equivalent for finite valid inputs under the existing one-sided fixture model; isotropic lights retain the original branch. No lighting model or acceptance threshold change. Shader generators, SPIR-V, generated headers synchronized.
- Native 720p v5_zero_light_720p: 59/60 checks, summed medians 8.667120 ms, p99 10.334796 ms, ratio 1.176597. Previous fused MRT median 8.723472 ms, p99 9.849013 ms. Eight final buffers byte-identical; median gap 0.333787 ms. Small historical unpaired timing improvement, p99 worsens but remains passing. Peak sampled GPU 69.71C. CPU reconstruction (v5_zero_light_analysis.json): 921600 geometry pixels, 16 light records, 276897 of 1146689 previously eligible receiver/light pairs have zero angular contribution (24.1475%); not an instrumented GPU branch count.
- Optional --lean-readback selects only the intermediate buffers needed by BVG. Full final-frame copy retained. Motion frames copy albedo, normal, opaque HDR, visibility and display; fixed pose frames copy opaque HDR, visibility and display. FrameGraph declares matching CopySource resources. All ordinary rendering passes retained.
- readback.csv records every frame's selected texture transfer bytes, copy GPU time and synchronous submit/wait CPU time. BVG validates schema, exact frame IDs, positive active copy timing and complete final capture; reports telemetry separately from existing summed rendering-pass budget. No timing samples removed. Axis-buffer transfer and CPU file output not included in texture copy telemetry.
- Theoretical 1080p texture readback volume for 8 motion and 8 temporal frames: full copies 3,450,470,400 bytes; selective copies 1,161,216,000 bytes (66.35% fewer). Actual native readback timing and image/sequence equivalence are not yet qualified. Calculation includes padded rows and full final frame.
- Release compilation, 16 CPU checker unit tests and six targeted CTests passed; existing unrelated MSBuild and line-ending warnings remain.

## Open
Three attempts to start selective native 1080p run skipped under 65C / 25% utilization preflight: 65.98C/0%, 65.58C/0%, 65.66C/24%. Do not infer native selective readback performance or 1080p shader equality until actual captures. Use the existing 83C cutoff. Need matched full vs selective instrumentation captures with same executable and poses, repeated timings, compare all intermediate and final raw buffers. Remaining 720p median budget and 1080p median/p99/pacing; exact mesh intersection audit. No production promotion, no commit/push. Shader backup artifacts/bvg_v5_light_checkpoint; capture/checker backup artifacts/bvg_v5_readback_checkpoint.

Run optional candidate:
.\bvg.cmd capture --resolution 1080p --boundary-gi --frustum --fused-mrt --lean-readback --temporal --motion --output artifacts/visual_guardian/new_run

## Follow-up native qualification (2026-12-02)
All six requested new native captures completed without a thermal stop: 1080p full and selective, 1080p final-only timing control, 720p full and selective, 1080p GI-zero oracle control. Same executable and matching capture options except readback policy for each full/selective pair. No production promotion.

| Capture | BVG gate | Sum of medians ms | p99 ms | p99/median |
|---|---:|---:|---:|---:|
| v5_full_720p | 60/60 | 8.206352 | 9.167250 | 1.109134 |
| v5_lean_720p | 60/60 | 8.223392 | 9.062011 | 1.102660 |
| v5_full_1080p | 60/63 | 11.972864 | 33.622666 | 2.811425 |
| v5_lean_1080p | 60/63 | 11.826112 | 49.760128 | 4.207780 |
| v5_no_intermediate_1080p | 52/54 | 12.012800 | 13.553463 | 1.102484 |

Both 720p runs pass the unchanged summed GPU-pass budget, not end-to-end frame rate. 1080p final-only control excludes intermediate temporal/motion and cross-resolution checks, so its gate count differs. Its improved pacing supports a readback/instrumentation association, not proof of causation. Single-run comparisons; external GPU load and clocks not controlled.

Measured texture copy volume full->selective: 720p 1,533,542,400->516,096,000 bytes; 1080p 3,450,470,400->1,161,216,000 bytes (both 66.3462% reductions). 720p motion median GPU copy 7.327168->2.544880 ms; fixed-pose 7.324480->1.689024 ms. 1080p motion 16.713184->9.452512 ms; fixed-pose 32.765664->14.882304 ms. Despite lower transfer volume and median copy cost, 1080p pacing is worse for the selective single run. Peak sampled temperature across the five gate runs 77.48 C.

New verifier tools/verify_bvg_readback_pair.py compares all raw file hashes and exact readback policy/volume. Both pairs retain all 99 files, but strict equality fails: 6 changed files at 720p, 18 at 1080p. No changed pixel exceeds the existing display/HDR tolerances; maximum display delta one code, maximum scaled HDR errors 5.446375e-5 and 5.856157e-5 respectively, no depth/alpha differences in changed files. At 1080p two distinct HDR hashes recur at the identical fixed pose in both modes. Cause not proven; not exclusively a selective-copy issue. Keep strict repeatability failure open. Lean 720p final eight buffers exact against V4, lean 1080p six exact and small planar/glass HDR differences, display exact. Inspected lean 1080p filmic image.

Independent 1080p GI-zero FP64 oracle: 2,073,600 samples, 2,073,073 unambiguous, 527 excluded, one mismatch at (750,560), scaled error 0.155527139 vs .003 tolerance. X-Ray depth-matched instance 141, architecture/v63_operations_repaired/graphite.glb, triangle 699, depth error 1.16594e-5m. Root cause unverified. Do not waive this discrepancy. Nineteen selected CTests passed (shader sync, BVG CPU/standalone, frustum, shadow pages/local shadows, deferred light lists, FrameGraph and fuzz, sun filter). Existing thresholds unchanged. No claim of full repository test coverage.

Evidence: artifacts/visual_guardian/v5_readback_pair_{720p,1080p}.json, v5_native_oracle_1080p.json, v5_oracle_pixel_xray.json and capture directories above. Remaining priorities: 1080p GI cost, correlated timing spikes, fixed-pose HDR repeatability, isolated direct-light oracle mismatch, mesh intersection audit. Selective capture remains opt-in.
