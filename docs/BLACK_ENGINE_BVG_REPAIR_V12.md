# BVG renderer repair V12 - 2026-12-03

Optional two-page static directional shadow coverage. Not a production promotion.

## Diagnosis and implementation
Remaining chromatic candidates were largely far terrain (valley/cliff GLBs), outside the original 50m projected near sun page. Original out-of-domain fallback was unoccluded. Added --far-sun (native --bvg-far-sun): 4096x2048 D32 atlas with unchanged 2048-square near page and 2048-square secondary page, same shadow UBO size (previously unused padding contains matrix and policy). Project source AABB corners into light basis; scene-wide caster depth range. Secondary page fixed 128x128m about original camera light-space center (6.25cm texels). Shader selects near page first, secondary only outside near. Both main visibility and reflected shading use selected matrix, bias and tile-bounded taps. No cross-tile sampling. Static pages; no moving-camera clipmap update or transition blending. Out-of-domain fallback still exists beyond both pages; near depth clipping unchanged. Additional atlas storage 16MiB.
First --wide-sun experiment (secondary footprint 1027.84x2134.58m) reduced candidate counts but coarse filtering caused concern; retained only as experiment, not preferred. 32 sampled center rays: 24 clear, 8 blocked. Filtered visibility is not equivalent to center-ray truth.
BVG adds conditional SHD-008 (all final-frame geometry receivers covered by either page) and SHD-009 (secondary raster coverage). Legacy single-page checks unchanged. Independent verify_bvg_sun_atlas.py verifies matched inputs, exact near atlas, near visibility and coverage; traces sampled opaque mesh depths at actual secondary filter tap centers. Excludes alpha-cutout and does not qualify dynamic scenes.

## Native results
| Metric | V11 720p | V12 720p | V11 1080p | V12 1080p |
|---|---:|---:|---:|---:|
| GPU summed-pass median ms |7.538880|7.322176|10.709824|10.462384|
| p99 ms |8.330747|7.816552|12.207715|11.071633|
| Bright ridges |1686|1402|4153|2997|
| Dark ridges |2933|2520|6740|5343|
| Sharp boundaries |7868|7131|16287|14315|
| Chromatic |188|10|627|23|
| Acne |0|0|0|0|
| Contact inversion |1679|1211|2877|1889|
| Spike |78|49|317|145|
| Underlit |7|7|15|15|

At 1080p, far-page chromatic candidates 604 to 0; near remains 23. Contact near 1796 to 1778, far 1081 to 111; this is not an indoor contact-shadow repair. Review masks are not confirmed defect counts. No thresholds weakened. Both images inspected. 
720p 915427 near + 6173 secondary receivers; 1080p 2059757 near + 13843 secondary; no outside receivers and no changed near visibility bytes. Near atlas exact to V11 at both resolutions, full two-page atlas exact across resolutions. Geometry, camera, materials, emission and point atlas matched. Sampled 384 distinct secondary texels, all within 2cm mesh-depth tolerance, max error .00632944m. Twenty clear center rays average .56098 filtered visibility; four blocked rays .09118. Residual false darkening/filtering needs investigation, not a fully validated physical result.
1080p matched GI-zero oracle 2071200 unambiguous comparisons, zero mismatches, max scaled error .000610820. Final BVG 720p 61/68; 1080p matched control 63/74 (seven lighting review, two attribution review, two timing failures). Both new shadow checks pass. LFX-009 passes, GI-only 5486, direct-only 26688. Temporal, motion, cross-resolution pass. Single-run summed GPU pass duration, not gameplay FPS. Peak sampled refined captures <=63.37C. Release compilation and 21/21 selected CTests pass; existing MSBuild warnings remain. No commit/push or baseline promotion.
Evidence: artifacts/visual_guardian/v12_far_sun_720p (wide), v12_mid_sun_{720p,1080p}, v12_mid_sun_audit_720p, v12_mid_sun_zero_1080p, v12_mid_sun_oracle_1080p.json, v12_final_720p, v12_final_attributed_1080p. Checkpoint artifacts/bvg_v12_sun_atlas_checkpoint.
Next: independent receiver-plane filtering at distant terrain, indoor contact transport, 1080p budget, and broader coverage/update qualification.
