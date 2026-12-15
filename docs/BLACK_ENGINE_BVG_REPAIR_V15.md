# BVG renderer repair V15 - 2026-12-03

Native per-primitive raster depth slopes, Vulkan fourth MRT support and independent geometric-normal validation. The sampled far-sun visibility oracle passes at both resolutions. Full renderer quality and 1080p performance gates remain open.

## Implemented
- Vulkan RHI capability SupportsTextureMrt4V1 (other backends default false), four attachment arrays, ordered format/count validation, fourth fused-material output ABI and matching precompiled SPIR-V recognition.
- New generated mapped/unmapped fused G-buffer variants output dFdxFine/dFdyFine(gl_FragCoord.z) before divergent alpha discard. Fourth RGBA32_Float attachment stores two slopes, reserved zero and validity flag. No vertex format change or shading-normal substitution.
- --raster-plane / --bvg-raster-plane requires fused MRT and far-plane, excludes coherent and shaded-normal fallback flags. FrameGraph explicitly tracks raster write, shadow visibility read and final readback. Main far-page filter analytically reconstructs world derivatives from projection and primitive slopes. Finite, nonsingular, bounded gradient policy retained; reflected path uses existing normal and expanded cap.
- New bvg raster-plane-audit validates native attachment coverage/finite values and sampled geometric normals against independent source-triangle picks. Three synthetic tests; CTest entries added for new shader sync and far receiver, sun tap and raster plane CPU tests.
- Fourth attachment costs 14.0625 MiB at 720p and 31.640625 MiB at 1080p, plus corresponding readback allocation. Compression and reuse for GI/local shadows are future experiments.

## Native results (Vulkan, matched Station 04)
| Metric | V12 720p | V15 720p | V12 1080p | V15 1080p |
|---|---:|---:|---:|---:|
| Connected-patch sampled interval failures |16|0|16|0|
| Mean interval error |.223087|.00004035|.201680|0|
| Sampled maximum normal error (degrees) |n/a|.403280|n/a|.538669|
| GPU summed-pass median ms |7.322176|7.735280|10.462384|11.031520|
| GPU summed-pass p99 ms |7.816552|8.622785|11.071633|11.622975|
| Bright ridge candidates |1402|1467|2997|3404|
| Dark ridge candidates |2520|2607|5343|5767|
| Sharp boundary candidates |7131|7386|14315|15009|
| Chromatic candidates |10|10|23|52|
| Contact inversion candidates |1211|1374|1889|2292|
| Spike candidates |49|50|145|164|
| Underlit candidates |7|7|15|15|

48 sampled receivers (24 per resolution), 768 unique tap centers across the two runs, 767 unambiguous raster depth comparisons; zero discrepancies exceeding 2cm. Classified filter weight 78.14% / 80.19%; remaining outside/edge weight unresolved. Sampled opaque geometry only; no complete filtered-sun, alpha-cutout, moving-cascade or all-pixel certification. Both independent normal audit and sun-tap gate pass at both resolutions; max errors .4033/.5387 degrees, mean .1642/.2750. All 921600 / 2073600 depth-valid pixels have finite, valid attachment data. Last V14 failing 720p sample (654,233) changes 137 ->151, inside [150.91,179.38] codes.

Eight original source input buffers byte-identical to matched V12. Near receiver visibility unchanged across all 915427 / 2059757 receivers. Far changed 4686/6173 and 10650/13843; no outside-domain changes. V12 flag-off replay on new executable byte-identical across 13 checked buffers including original HDR, glass HDR, visibility, display, shadow atlas, G-buffer and uniform. V15 61/68 at 720p, 62/71 at 1080p; 720p timing all pass, 1080p median and p99 fail. Motion checks pass. Peak sampled GPU 59.55C /63.2C. Single-run summed durations, not gameplay FPS. Several lighting-review masks grow; no threshold relaxation, no baseline promotion. V12 stays preferred.

Release capture target builds, generated shader/SPIR-V checks pass, 59 standalone BVG selftests pass. Full native test sweep and non-Vulkan four-target support not claimed. Existing MSBuild/C4996 warnings remain. No commit/push.

Evidence: artifacts/visual_guardian/v15_raster_plane_{720p,1080p}, v15_sun_tap_oracle_{720p,1080p}.json, v15_raster_normal_audit_{720p,1080p}.json, v15_reference_sun_audit_1080p, v15_reference_receiver_audit_1080p.json, v15_v12_policy_replay_720p. Pre-edit checkpoint artifacts/bvg_v15_raster_plane_checkpoint.

Next: compress slopes into narrower loss-bounded attachment, qualify GPU timing and broader sample set, then reuse primitive geometry for independent local-light and GI contact transport. Keep all review masks visible.
