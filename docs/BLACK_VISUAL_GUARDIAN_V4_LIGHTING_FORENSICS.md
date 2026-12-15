# Black Visual Guardian V4 — lighting forensics

## Current BVG checkpoint (2026-12-08)

**Current-scene V58: 60/68 original, 61/71 expanded.** Best archived result: 61/68 and 62/71. V46 remains the accepted experimental baseline. The matched GI-on / GI-zero pair is now available for residual lighting attribution. Neither the lighting masks nor the p99 timing miss are closed. [Current evidence and gate ledger](BVG_CURRENT_EVIDENCE.md).

2026-12-02. CPU-only upgrade and archived Station 04 replay. No renderer changes.

## Purpose
The user identified bright wedge artifacts beneath cart wheels, triangular ceiling patterns around duct supports and abrupt shading on the orange case despite V7's 61/61 720p gate. V4 expands the native quality gate beyond broad ROI statistics.

## Implementation
- bvg_lighting.py: default LFX-000 coverage and LFX-001..008 review checks (bright/dark ridges, sharp boundaries, chromatic discontinuity, alternating acne-like structure, contact inversion, isolated spikes, dark patches). Four orientations, scale-normalized pixel offsets, material/normal compatibility, planar projective-depth residual, sun visibility suppression, linear HDR/albedo proxy. Excludes low-albedo, metallic/glossy, emissive and leaf receivers. Cross-dilated connected components with exact active-pixel counts; grouped regions and peak score, PNG masks, combined overlay, HTML and SHA-256 evidence. NumPy-only run-length union-find; no new dependencies.
- Optional --lighting-control adds LFX-009..011: nonnegative non-leaf GI (existing 1e-5 tolerance), GI and direct component boundaries. Verifies identical camera except GI flag, geometry, visibility, emission/leaf metadata, shadow atlases and light records. GI-zero also changes leaf BSDF; those pixels cannot isolate GI. Reject incomplete controls.
- New lighting-rays command samples flagged pixels and strongest eligible local lights, intersects original opaque GLBs independently in FP64, compares source intersections to actual point-atlas texel depths; reports edge ambiguity, potential missing casters or unexpected depths. Not exhaustive, does not certify GI transport, dynamic transforms, alpha cutouts, arbitrary LOD or area-light shadow fidelity.
- 11 synthetic unit tests include smooth/material/sun controls and injected wedge, stripe, chromatic seam, acne, contact brightening, isolated spike, underlighting, negative GI and atlas-depth classification. Historical positive-control ROIs are only in the optional known-report regression verifier, never the detector.

## Archived native replay
| Capture | Old gate | New gate |
|---|---:|---:|
| V7 720p, no-cert | 61/61 | 62/70 |
| V7 1080p, cached | 62/64 | 64/76 |

720p eight lighting review failures; 1080p ten lighting review failures plus two performance failures. Non-leaf GI invariant passes. At 1080p, 1,701,100 pixels tested (82.036% of image); 22,595 leaf pixels excluded. New review findings are not confirmed physical errors; legitimate local shadows can trigger. Do not waive automatically. Thresholds for historical checks unchanged.

1080p bright ridge / sharp boundary counts in retrospectively annotated user-reported regions:
- vent ceiling: 1,610 / 3,888
- cart wheel streak: 749 / 1,044
- left wheel: 116 / 287
- orange case: 0 / 281
All four regions also localized at 720p. Actual red overlays inspected. Matched GI-zero attribution finds 2,927 GI vs 225 direct sharp-edge candidates in vent region; 887 vs 713 in cart wheel streak; 76 vs 286 in orange case. These masks can overlap; attribution is not proof of cause.
Independent shadow geometry expanded sample: 34 spatially sampled candidate pixels, 75 unique eligible point atlas texels, all 75 match within depth tolerance; 117 opaque instances, 2,635,722 source triangles. Earlier 41-texel sample also all matched. No universal visibility claim.

## Validation
11 new tests passed; archived selftest 33 checker + 16 standalone + 11 lighting = 60 cases passed. Three selected CTests passed after removing SciPy dependency (CMake Python lacks SciPy). NumPy component labels exact against independent SciPy cross dilation / 8-connected labels for 300 randomized masks. Known-report replay checks pass both resolutions. Existing historical native failure expectation extended to include eight review IDs; old invariant expectations retained. No GPU renders or production promotion; no commit/push. Existing unrelated changes preserved.

Evidence: artifacts/visual_guardian/lighting_forensics_v4_{720p,1080p}, lighting_forensics_final_1080p, lighting_forensics_known_artifacts.json. Final report includes overlay, masks, component details and hashes. See standalone README for CLI and limitations. Next: use matched controls and exact GI probe/transport validation to repair highlighted regions, add native analytic area-light/contact/visibility fixtures, and qualify across other camera poses/material classes.
