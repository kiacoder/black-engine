# Black Engine / Visual Guardian — current evidence

Updated 2026-12-08 from the existing V58 native capture logs, reports, and provenance proof. This page separates the latest current-scene diagnostic run, the best archived run, and the accepted experimental baseline.

## Gate ledger

| Evidence | Original checks | Expanded checks | GPU summed-pass median | GPU summed-pass p99 | Disposition |
|---|---:|---:|---:|---:|---|
| V58: current Dec 7 scene, queue-vector + chart50, manifest rebound | 60/68 | 61/71 | 7.849024 ms | 10.528535 ms | Diagnostic only; p99 and lighting remain open |
| Best archived comparison, queue-vector + chart50 | 61/68 | 62/71 | 7.851248 ms | 8.069748 ms | Best recorded diagnostic score; not promoted |
| V57 Area16 opt-in | 60/68 | 61/71 | 9.425040 ms | 9.639496 ms | Rejected: median over budget, no lighting gate closed |

V46 remains the accepted **experimental** baseline. The current median passes the 8.333333 ms limit; BVG-PERF-002 misses the 10.416667 ms p99 limit by about 0.112 ms. These are summed GPU pass times, not end-to-end frame times or a gameplay FPS claim.

## What changed after the initial V58 handoff

The current scene was not reverted. The archived and current GPU GI snapshots are byte-identical (16,612,496 bytes), and the runtime GI geometry block matches the snapshot. The rebind updated the manifest fingerprints and dependent field fingerprints for this matching data. It did not rebake GI or change radiance, chart sample payloads, geometry or shaders. Native validation stayed enabled. Both current-scene captures completed 80 frames at 1920 x 1080. The scoped rebind is not a reusable justification for scenes whose exports differ.

- Provenance proof (local-only evidence: `artifacts/visual_guardian/v58_gi_manifest_equivalence/manifest_rebind_proof.json`)
- GI-on capture log (local-only evidence: `artifacts/visual_guardian/v58_manifest_rebound_current/capture.log`) and matched GI-zero capture log (local-only evidence: `artifacts/visual_guardian/v58_manifest_rebound_gi_zero_matched/capture.log`)
- Original 68-check report (local-only evidence: `artifacts/visual_guardian/v58_manifest_rebound_original68/report.json`) and expanded 71-check report (local-only evidence: `artifacts/visual_guardian/v58_manifest_rebound_expanded71/report.json`)
- [Initial V58 evidence and archived experiments](BLACK_ENGINE_BVG_REPAIR_V58.md)

The capture paths above refer to local evidence on THINKCOCO and may not exist in a clean clone. The report totals and failure counts below are recorded here so the evidence can still be understood without the capture files.

## Current failures

| Check | Affected pixels / measured value | Scope |
|---|---:|---|
| BVG-PERF-002 | 10.528535 ms p99 | Original and expanded |
| BVG-LFX-001 | 3,393 | Original and expanded |
| BVG-LFX-002 | 5,715 | Original and expanded |
| BVG-LFX-003 | 15,031 | Original and expanded |
| BVG-LFX-004 | 52 | Original and expanded |
| BVG-LFX-006 | 2,250 | Original and expanded |
| BVG-LFX-007 | 138 | Original and expanded |
| BVG-LFX-008 | 15 | Original and expanded |
| BVG-LFX-010 | 5,412 | Expanded only |
| BVG-LFX-011 | 27,353 | Expanded only |

These mask counts may overlap; do not sum them as unique affected pixels. Neither profile is green.

## Resume order

1. Reuse the current-scene GI-on / GI-zero captures. Confirm binary, camera, inputs, and profile are matched before comparing. Run the existing audits to separate direct-light, shadow-depth, and GI behavior.
2. Repeat the timing check under matching conditions and keep individual pass timing and evidence. Avoid redundant raw exports, especially with low disk space.
3. Validate targeted fixes with the existing thresholds; record residuals and use independent physical controls where appropriate.
4. Require 68/68 original and 71/71 expanded, then repeat relevant checks across views and resolutions before discussing promotion. Do not silently lower thresholds, disable detectors, or replace the accepted baseline.

Documentation reconciliation only: no renderer or test code changed, no fresh rendering or test run, no commit, push, or promotion.
