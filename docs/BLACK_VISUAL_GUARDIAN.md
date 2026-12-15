# Black Visual Guardian (BVG) — V1

## Current BVG checkpoint (2026-12-08)

**Current-scene V58: 60/68 original, 61/71 expanded.** Best archived result: 61/68 and 62/71. V46 remains the accepted experimental baseline. The original and expanded Station 04 v63 profiles remain strict; the latest native evidence is diagnostic only. [Current evidence and gate ledger](BVG_CURRENT_EVIDENCE.md).

2026-12-02. Deterministic, CPU-side render-buffer validation of the experimental Vulkan Station 04 v63 main-room capture. No AI, internet, or visual review is required for the implemented checks. Production renderer unchanged.

## Usage
From the repository root, with the Release capture executable built and the Station assets available:
```powershell
python tools/run_visual_guardian.py --resolution 1080p --output artifacts/visual_guardian/run_001
```
Output path must be new. The runner captures 80 native frames, monitors GPU temperature (preflight <=70 C, cutoff >=83 C), enforces a capture timeout, then runs the validator. Exit 0 = all required checks passed; 1 = graphics failures; 2 = invalid/incomplete native run. A thermal stop or missing artifact is never a pass.
```powershell
python tools/black_visual_guardian.py artifacts/renderer_visual_repair_v1/1080p_gi_foliage --resolution 1080p --output artifacts/visual_guardian/replay_001
python tools/test_visual_guardian.py
python tools/test_visual_guardian.py --capture artifacts/renderer_visual_repair_v1/720p_gi_foliage
ctest --test-dir build -C Release -R black_visual_guardian_cpu --output-on-failure
```
Python requires NumPy and Pillow. Use --reference with an intentionally approved same-resolution same-camera capture for exact G-buffer and bounded display-image regression comparisons. No automatic baseline updates. Profile thresholds and regions live in tools/visual_guardian_station04.json. Camera identity is checked before accepting geometry/optical results.

## Validation
- Geometry: finite bounded depth, reconstruction vs linear HDR distance, normal lengths/orientation, material roughness, geometry coverage, finite/nonnegative HDR, background depth.
- Shadows: channel agreement, lit-floor acne and bias regression, visibility coverage, finite bounded sun/point depth atlases and nonempty caster coverage.
- Illumination: near-black fraction and fixed scene windows/corner regions, finite emissive buffer and coverage, authored visible emission, foliage tag coverage and luminance, window chroma.
- Glass: finite nonnegative HDR, unchanged opaque distance, glass depth range, no changes outside unambiguously visible glass, normal lengths/tint bounds, visible coverage and actual composite/reflection contribution.
- Independent planar oracle: FP64 dielectric Fresnel, thin-pane transmission and bilinear planar samples with roughness/depth gating. Only selected planar panes (not SSR); excludes depth-branch ambiguity using a conservative 1/16-texel interval, requires at least 50% unambiguous selected samples, reports coverage, exclusions, maximum and p99.9 scaled error. Current threshold .003 scaled error; not a universal proof of physical realism.
- Display: output alpha, clipping and dynamic range. Visual targets: room ceiling and wall brightness ratios, missing reflected sky, highlight clipping. These are explicit provisional fixture targets, not universal rendering laws.
- Performance: sum of median named GPU pass durations after warmup, compared to 8.333 ms (120 FPS target). This is not end-to-end frame time.
- Optional reference: exact albedo/metallic, normal/roughness and depth; display max-channel delta >8 allowed in at most 0.1% of pixels.

Each report includes stable bug IDs, pass/fail, stage, measurement, threshold and where applicable affected pixel count, bounding box, and binary diagnostic mask. report.json is written in the diagnostics directory; run.json and native capture.log record execution state and thermal samples. Missing/invalid buffers fail their group. Checks do not modify capture buffers.

## Verified evidence
- Archived 1080p capture: 41 PASS / 5 FAIL. Ceiling contrast 12.7035 vs <=6; wall contrast 7.7315 vs <=5; black reflected background 100% vs <=1%; white clipping 0.6578% vs <=0.5%; summed median GPU passes 20.5704 ms vs <=8.3333 ms.
- Planar oracle: 78,133 unambiguous native 1080p samples; 4,675 excluded by depth-filter ambiguity (94.35% coverage); zero mismatches above .003. Maximum scaled error .0003122. Earlier two discrepancies were traced to tap depth comparisons within the subtexel uncertainty interval, not deleted individually.
- Fresh autonomous native 720p gate: 41 PASS / 5 FAIL, exit 1, same five defects; summed median passes 15.5663 ms. No screenshot interpretation required. Evidence: artifacts/visual_guardian/native_gate_720p/diagnostics/report.json.
- 21/21 checker tests passed (6 self-contained core cases, 15 native-replay cases including 14 intentionally injected fault classes). Faults are injected into private array copies; capture files unchanged. Focused CTest 4/4 passed, including BVG CPU registration.

## Limits and next work
V1 is not a universal image-quality judge. It does not yet independently certify temporal flicker, TAA ghosting, spatial aliasing, general UV stretching, hidden geometry intersections, full SSR, physically correct GI transport, dynamic scene validity, or all possible material errors. Existing specialized shadow/cluster/emission oracles remain separate. Exact G-buffer references detect a change but do not determine whether an intentional scene edit is correct. Add deterministic analytic geometry/UV fixtures and per-object IDs, multi-frame camera sweeps, high-resolution/temporal reference comparisons, independent slope-corrected shadow/GI oracles and multi-scene profiles. Automate opt-in native gate in CI when suitable GPU and test assets are available; CTest currently registers CPU checker tests, not an always-on GPU run. No automatic repair or AI model. No commit/push performed.
