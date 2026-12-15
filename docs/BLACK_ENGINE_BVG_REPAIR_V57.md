# BVG renderer repair V57 — 2026-12-08

Handoff update: [V58](BLACK_ENGINE_BVG_REPAIR_V58.md) contains the completed matched-manifest geometry audits and byte-identical GI export comparison. V57 results below remain historical.

## Result

V56 archived queue-vector + chart50 capture: original 61/68, expanded 62/71; all original performance, temporal and motion gates pass. Summed medians 7.851248 ms, p99 8.06974784 ms. Seven original LFX failures remain. No thresholds changed.

## Experimental area-light repair

Opt-in `--bvg-area16`: 4x4 Gauss quadrature, 130-texel submaps, 6240x4160 atlas (103833600 bytes). Separate deferred queue, GI-zero, geometric and mapped planar equal shaders. Original shader sources and defaults retained. Four generated SPIR-V variants compile and validate; Release capture target builds. Two 80-frame native captures completed using archived `scene_pre_dec07_seam_repair.txt`, SHA256 00069ed93183a55a4efad7dfa9e5d2805e12bc23ace47967b87adef1f8b7d339, matching V56 manifest. Current scene.txt changed Dec 7 and fails baked surface fingerprint; do not bypass or revert current scene. Archive pathname accepted only in area16 surface-GI experiment; fingerprint validation retained. Initial two failed capture attempts retained. Guardian validates explicit atlas dimensions and byte counts with unchanged quality limits. 18 Guardian unit tests and 4 volume audit tests pass.

| Check | Queue chart50 | Area16 |
|---|---:|---:|
| Original |61/68|60/68|
| Expanded |62/71|61/71|
| PERF-001 summed median ms |7.851248|9.42504|
| LFX-001 |3393|3415|
| LFX-002 |5715|5515|
| LFX-003 |15031|13473|
| LFX-004 |52|52|
| LFX-006 |2250|2268|
| LFX-007 |138|134|
| LFX-008 |15|30|
| LFX-010 |5412|5412|
| LFX-011 |27353|23795|

Reject promotion: performance regression and mixed lighting counts. No lighting gate closed. Evidence: artifacts/visual_guardian/v57_original68_queue_chart50/report.json, v57_full_queue_chart50_baseline/report.json, v57_area16_original68/report.json, v57_area16_expanded71/report.json, v57_area16_main_retry and v57_area16_zero capture directories.

## Diagnostic evidence

Independent volume/sky replay added opt-in subset path (strict original 74-sample mode retained): 10/10 volume witnesses matched, max scaled error 1.03234e-6, no unresolved or budget exhaustion. Prior 37 chart and one oriented witness replay also matched. Direct BRDF replay against captured shadow maps: 149844 unambiguous of 150000, zero mismatches at existing tolerance, 156 ambiguous excluded; max scaled error .000322811. This is implementation validation, not physical ground truth.

Opaque geometry audit 529/530 shadow texels matched, one known subpixel ambiguity, zero missing casters. LFX011 121/121 matched. Independent area-emitter reference uses exact opaque intersections and 4/16/64 Gauss samples; three of four selected pairs show lower absolute contrast with 64 samples, one sun-only pair unchanged. IMPORTANT: those geometry-dependent audits used the Dec 7 manifest rather than the archived capture manifest; treat as provisional until repeated with matched manifest and assets. No full path-traced reference or alpha-caster verification. Evidence v57_full_shadow_geometry.json, v57_area_emitter_reference.json, v57_direct_native_oracle.json, v57_lfx010_011_volume_sky_audit.json. Three synthetic ray checks passed.

## Next

Rebake or independently validate GI fields for the current Dec 7 scene; repeat geometric audits on hash-matched fixture; investigate physically justified sun/receiver and GI-only discontinuities and efficient emitter visibility integration. Retain all seven original and nine expanded LFX checks, without mask suppression or threshold relaxation. Existing dirty work preserved; no commit/push. Source checkpoint and old capture executable in v57_area16_source_checkpoint. V46 remains accepted experimental baseline; queue chart50 is the best scored V57 candidate, not promotion.
