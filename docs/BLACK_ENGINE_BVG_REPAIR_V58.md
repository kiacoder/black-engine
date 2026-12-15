# BVG V58 — handoff checkpoint — 2026-12-08

> **Later V58 evidence supersedes the active status and resume order below.** The current-scene native runs completed after metadata-only rebinding with byte-identical GI inputs. Their reports show **60/68 original and 61/71 expanded**. See the [current evidence and gate ledger](BVG_CURRENT_EVIDENCE.md). The original handoff below remains an archived record; no V58 renderer candidate was promoted.

Status: diagnostic work only; paused at user request. No V58 renderer candidate qualified. V46 remains the accepted experimental baseline. Best verified chart50 queue-vector capture: 61/68 original, 62/71 expanded. Target remains 68/68 and 71/71, with no threshold relaxation, detector suppression or automatic promotion.

## New evidence recovered at handoff

- `v58_shadow_geometry_matched64.json`: archived scene manifest SHA-256 00069ed93183a55a4efad7dfa9e5d2805e12bc23ace47967b87adef1f8b7d339. 320 sampled receiver pixels; 2355 sampled texels: 2353 matches, one edge-ambiguous, one potential unexpected depth, zero potential missing casters. Audit passed=false. The unresolved LFX-002 case repeats light 7 / face 3 / sample 0 / texel [59,26], atlas depth 2.7580197 m versus mesh 2.8630012 m (wood.glb triangle 95). The LFX-003 edge-ambiguous sample has a depth difference of about 0.000021 m. These are sample-level results, not full-scene certification.
- `v58_area_emitter_reference_matched8.json`: same archived manifest hash; eight LFX-011 witness pairs, exact opaque-geometry intersection and 4/16/64 Gauss samples. Seven pairs have reduced absolute contrast at 64 samples (one difference is very small); one sun-only pair is essentially unchanged. The sun and emission remain captured controls. No full path-traced reference or alpha-cutout certification. This supersedes the manifest-mismatched V57 geometry audit for these samples.
- `v58_gi_manifest_equivalence/archived.gip` and `current.gip`: both 16,612,496 bytes, identical SHA-256 97a10e397961870d820a683cbc735a5793b4a02baaa4b6c400de57c1046a3162. This establishes equality of these two exports only, not equality of every scene asset or validity of a rebaked surface cache. The current scene manifest is still not qualified by the native surface fingerprint check. Do not bypass it or overwrite the user's December 7 scene.

## Gate ledger

| Check | Queue chart50 | Area16 |
|---|---:|---:|
| Original |61/68|60/68|
| Expanded |62/71|61/71|
| GPU summed median ms |7.851248|9.425040|
| GPU summed p99 ms |8.069748|9.639496|
| LFX-001 |3393|3415|
| LFX-002 |5715|5515|
| LFX-003 |15031|13473|
| LFX-004 |52|52|
| LFX-006 |2250|2268|
| LFX-007 |138|134|
| LFX-008 |15|30|
| LFX-010 |5412|5412|
| LFX-011 |27353|23795|

Area16 is rejected for promotion; it adds a median timing failure and closes no lighting gate. V57 Release capture build, four SPIR-V variants, 18 Guardian tests, four volume audit tests and two 80-frame captures passed in their respective scopes. See [V57](BLACK_ENGINE_BVG_REPAIR_V57.md). V58 evidence is recovered from existing files, not a new test execution during the documentation handoff.

## Resume order at the original handoff (historical)

1. Confirm current scene and asset provenance; inspect GI export/field builders and cache fingerprints. If equivalent, regenerate and validate derived fields with genuine current-manifest provenance; otherwise rebake. Preserve old and new artifacts.
2. Run current-scene native matched GI-on/off controls and original/expanded Guardian reports using queue-vector chart50. Preserve strict manifest and input matching.
3. Investigate sun-only, shadow-map receiver/coverage and GI-only witness groups using independent physical references. Test adaptive emitter integration only with holdout and unchanged quality/performance limits.
4. Require 68/68 original and 71/71 expanded, repeat across views/resolutions and record performance, then consider promotion. No claims of gameplay FPS or production readiness based on summed-pass timing.

All evidence paths are under `artifacts/visual_guardian/`. Current dirty worktree and existing scene edits must be preserved. No commit/push/reset/clean. At handoff free C: space is approximately 6.0 GB; avoid redundant raw captures. Read [NEXT](NEXT.md), [CURRENT_STATUS](CURRENT_STATUS.md) and [AI_HANDOFF](AI_HANDOFF.md).
