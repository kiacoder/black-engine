# BVG renderer repair V17 - 2026-12-03

Local area-light source geometry oracle, contact replay and isolated native metric bias experiment. V12 remains preferred overall; V16 preferred over V17 for further compact-plane experimentation until wider regressions are resolved.

## Contact attribution and independent geometry
From the 863 direct-dominated 1080p contact pairs, FP64 brute-force BRDF/PCF replay matches 1646/1646 unique pixels against matched V12 GI-zero control, max scaled error .000171815. 471 pairs local-visibility-dominated, 367 sun-dominated, 1 unshadowed-local-dominated, 24 mixed. This is attribution, not proof of defects. Primitive slopes alone change zero pair contrasts; 5mm metric-bias hypothesis changes four pairs.

New local-tap-oracle uses opaque source ray intersections, indexed shared-edge near-coplanar receiver patches, independent nearest caster and sampled atlas agreement, comparing existing normalized bias, compact raster slopes, compact slopes + 5mm metric bias, mesh slopes + metric bias. Eight initial spatially selected pairs: ten matched receivers, six no supported area light, 160 classified taps (76 clear,84 blocked), 147 unique rays, zero incorrect decisions. Then target all four replay-changed receiver/light combinations: 64 classified taps (29 clear,35 blocked), 44 unique rays. No unresolved or atlas mismatches in either sample set. Seven incorrectly lit taps existing and raster-only; zero with raster-metric and mesh-metric, zero false shadows. These are selected tap results, not full-scene or all-light certification.

Confirmed cases: (791,655) teal.glb blocked by blue.glb, four taps, 3.628cm light-face depth gap; (802,691),(801,691),(816,690) floor.glb blocked by rubber.glb, three taps, 3.463cm gap. The constant normalized bias erases these occluders. Source meshes/manifest and capture hashes retained.

## Isolated native experiment
--local-metric / --bvg-local-metric requires compact raster plane and receiver repair, excludes legacy metric flag. Dedicated GI resolve shader variant adds binding 14 with strict Vulkan layout validator and FrameGraph read dependency; reconstructs local light plane using primitive slopes, applies 5mm metric depth bias. Area policy 5. GI receiver and reflected-light shading retain prior formulas. Native GI-zero oracle extended to recognize policy 5; not yet exercised on new capture.

1080p native GI-on capture completed. Ten matched input buffers identical to V16, camera differs only at area policy [47,0], HDR depth identical. All 863 pair deltas match CPU prediction within 5.635e-7; no errors >1e-4. Four predicted affected pairs confirmed in native output. 183772 exact HDR RGB changes, 38795 darkened and 4239 brightened by luma >1e-5. Do not equate every change to a fixed defect. Native timing 10.727536ms median /11.334647ms p99 (both gates fail); peak GPU 65.23C.

| Review mask | V16 | V17 |
|---|---:|---:|
| Bright ridge |3404|3428|
| Dark ridge |5767|5846|
| Sharp boundary |15009|15160|
| Chromatic |52|52|
| Contact inversion |2292|2341|
| Spike |164|166|
| Underlit |15|15|

V17 59/68 gates, no cross-resolution run (V16 62/71 includes three extra cross-resolution checks). Native whole-frame GI-zero qualification deferred twice by GPU utilization 32% >25% preflight. No 720p V17, non-Vulkan qualification, full native suite, commit/push or threshold relaxation. Broader review masks grew, so reject promotion. Existing MSBuild/C4996 warnings persist.

## Tooling
BVG 4.6 adds local-contact-replay, local-tap-oracle with optional replay selection, four synthetic tests, 65/65 selftests, 13/13 selected CTests, Release build and shader checks. Package artifacts/visual_guardian/black-visual-guardian-v4.6-local-tap-oracle.zip. Checkpoints artifacts/bvg_v17_local_oracle_checkpoint and bvg_v17_local_metric_checkpoint.

Evidence under artifacts/visual_guardian: v17_local_tap_oracle_1080p.json, v17_contact_replay_1080p.json, v17_changed_local_tap_oracle_1080p.json, v17_local_metric_1080p, v17_native_contact_comparison_1080p.json.

Next: classify newly introduced review masks and sample changed native pixels outside the original candidate set; compare adaptive metric bias and exact local geometry. Separately investigate 587 GI-dominated and 328 mixed contact candidates with source-geometry ray certificates. No global darkening or heuristic threshold changes.
