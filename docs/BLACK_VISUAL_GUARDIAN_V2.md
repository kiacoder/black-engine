# Black Visual Guardian V2 — forensic, temporal and cross-resolution diagnostics
2026-12-02. Extends V1's experimental Vulkan Station 04 validator; original production rendering unchanged.

## Implementation
- 50 base checks (+4); optional three cross-resolution checks and three fixed-pose temporal checks, up to 56. Optional checks require explicit flags and matching inputs.
- Coherent second-difference stripe residual in the known floor ROI; cancels constant and linear ramps. Not a general Fourier/aliasing detector.
- Per-frame summed GPU pass durations after warmup: median, p95, p99, max, p99/median, spike count; per-pass medians and p99. Require p99 <= 1.25x target frame budget and p99/median <=1.5. Excludes diagnostic forward reference. Allocation counter growth gate covers cluster buffers only, not whole-engine memory leaks.
- Cross-resolution area averaging to a shared 640x360 grid, smooth-neighborhood and all-pixel error checks. Camera/light policy and light-record equality required. Not a supersampled ground truth.
- Native --bvg-temporal flag: last eight frames use the final camera pose, retain alternating pass order, record camera, opaque HDR, visibility and SDR per frame. Validate camera bytes, exact file set, final capture identity and changed-pixel fractions. Fixed-pose repeatability only, no camera-motion ghosting certification. Extra readbacks may perturb timing.
- Local report.html with escaped text and linked failure masks, JSON regression ledger compares stable IDs and requirements. Missing checks never count as recovery; changed requirements separately classified. No automatic baseline promotion. SHA-256 fingerprints of profile, core/advanced checker and successfully mapped candidate buffers; native runner also records executable and manifest hashes. These are provenance identifiers, not a full scene dependency hash or security attestation.
- All new visual/performance thresholds are provisional fixture policy. No AI or network.

## Verified evidence
Release capture build passed. 29/29 Python tests including prior 14 native-buffer mutations and new synthetic temporal, spatial, pacing, resolution and ledger cases; CTest BVG CPU passed before final ledger test was added. Archived 720p and 1080p matched captures passed all three scale checks: smooth coverage .76332465, smooth bad fraction .0002615568, mean all-channel code error .9559331/255. 720p stripe residual 0, allocation growth 0, pacing ratio 1.035736. Sum of median passes 15.542368 ms; aligned frame sum p99 16.100156 ms fails 10.416667 ms gate.
Forensic replay 47 PASS / 6 FAIL (53 checks, temporal not requested). Ledger against historical incomplete pre-GI report: 8 recovered existing checks, 3 persistent failures, 0 pass-to-fail regressions among comparable checks, 11 newly available checks, 2 historical input-error IDs not retested. HTML + JSON generated and 14 mapped candidate buffers hashed. Output artifacts/visual_guardian/v2_forensic/report.html.
Native temporal launch blocked by GPU preflight >70 C; last sampled 86.66 C / 76% utilization. No native temporal pass claim. Build and CPU verification do not establish native integration correctness. No thermal limit override. No renderer quality fix, commit, push or production promotion.

## Run
python tools/run_visual_guardian.py --resolution 720p --temporal --cross-resolution artifacts/renderer_visual_repair_v1/1080p_gi_foliage --output artifacts/visual_guardian/v2_run_001
python tools/black_visual_guardian.py artifacts/renderer_visual_repair_v1/720p_gi_foliage --resolution 720p --cross-resolution artifacts/renderer_visual_repair_v1/1080p_gi_foliage --output artifacts/visual_guardian/v2_replay_001
Optional --previous-report PATH for ledger. New output directory required.

## Creative next directions (not implemented)
1. BVG Metamorphic Lab: equivalent scene transforms, light scaling, render-order permutations, energy inequalities; independent analytic fixtures.
2. BVG X-Ray: object/material IDs, geometric normals, UV derivatives, per-light contribution, GI confidence, reflection hit IDs; trace failed pixels to their producer.
3. BVG Oracle: independent offline path-traced reference with confidence intervals; compare separate direct, indirect, emissive and transmission components rather than only final color.
4. BVG Fuzz World: seeded adversarial scene generator targeting grazing angles, thin walls, extreme scale, mirrored transforms, overlapping UVs, moving lights and disocclusion. Minimize failing scene automatically.
5. BVG Time Machine: camera paths, motion vectors, reprojection/disocclusion masks, temporal shimmer/ghosting, repeated loop endpoints.
6. BVG Render Bisect: deterministic feature toggles and automated first-bad-commit search in disposable worktrees; avoid mutating active source or changing acceptance thresholds.
7. BVG Quality Frontier: compare quality metrics with frame cost and VRAM across optimization variants; reject regressions in protected metrics instead of optimizing one score.
