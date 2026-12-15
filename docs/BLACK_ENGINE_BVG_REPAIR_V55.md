# BVG V55 — independent volume/probe replay — 2026-12-06

## Result

**74/74 volume-path witnesses pass** against the matched native GI-zero control. The maximum scaled radiance error is 2.7230561535e-6 (acceptance threshold 0.003); p95 is 1.1126747951e-6 and median is 5.8780502341e-9. All 37 exactly-zero GI witnesses are zero in the CPU replay as well. No ray-budget exhaustion, unresolved weight, edge receiver, or out-of-domain receiver occurred.

The full contact-path inventory now accounts for all 132 unique sampled pixels: 56 planar-chart, 2 triangular-GI, 74 volume/probe, 0 oriented. The previously validated chart path maximum scaled error is 2.7205541409e-5; the triangle path maximum is 7.0286699001e-7. The volume result closes the last unvalidated dispatch class for this sampled contact set.

## Replay implementation and correction

`tools/bvg_volume_probe_audit.py` reconstructs the deferred shader's depth-derived geometric normal (including its silhouette fallback), world position, trilinear probe weights, normal-lobe selection, two-bit visibility certificates, cached per-cell BVH node lists, preorder escape traversal, full-BVH fallback, ray budgets, and unresolved-weight normalization. It checks matched GI-on/GI-zero captures: material, normal, depth, visibility, emission, light and shadow inputs match; per-witness HDR depth is identical; emissive leaf contribution is zero (`emission.a <= 1`); and all witness positions are below the outdoor-sky threshold. Thus the measured HDR delta isolates the volume GI contribution for this set.

The first diagnostic replay (11/74) was invalid: its CPU full-BVH walker incorrectly jumped over the children of an internal node (`count==0`). The shader increments to the next preorder node for internal nodes and uses the escape index only for missed bounds or completed leaves. The CPU oracle was corrected to mirror that traversal. This was an audit implementation bug, not an engine defect. `tests/test_bvg_volume_probe_audit.py` now covers both internal-child traversal and escape skipping; **2/2 tests pass**.

## Workload

- 235 cached rays; 308 full-BVH fallback rays
- 487 blocked and 56 clear traced rays; 49 certificate-blocked and 543 certificate-clear/unknown entries
- 72,011 BVH node visits; 9,940 triangle tests
- 0 budget exhaustions; 0 unresolved weight; 0 edge receivers

## Reproducible evidence

- `artifacts/visual_guardian/v55_volume_probe_audit_verified.json`
- `artifacts/visual_guardian/v55_current_contact_path_audit.json`
- `artifacts/visual_guardian/v54_chart50_current_contact_input.json`
- `artifacts/visual_guardian/v54_chart50_current_candidate/run.json`
- `artifacts/visual_guardian/v55_unit_test.log`
- `tools/bvg_volume_probe_audit.py`
- `tests/test_bvg_volume_probe_audit.py`

The report binds the GI field, surface chart, oriented and triangle fields, capture/control HDR buffers, path audit, contacts, and run manifest by SHA-256. This is an independent numerical replay of the baked volume transport and visibility data, not independent ground-truth irradiance or proof for unobserved scenes/cameras.

## Qualification decision

V55 closes the 74 sampled volume witnesses. It does **not** close the seven LFX lighting-review gates, the two performance gates, or release qualification. The current diagnostic chart-50 candidate remains rejected; V46 remains the accepted baseline. No production shader/default was changed, and no commit or push was made.

## Next

V56: expand physical point-shadow geometry sampling for LFX-001/002/003/006/007; join the validated GI path contributions to each residual mask; investigate LFX-004 chroma and LFX-008 underlit witnesses separately; profile the two performance failures on a controlled baseline/candidate pair. Do not clear masks or alter thresholds without physical evidence.
