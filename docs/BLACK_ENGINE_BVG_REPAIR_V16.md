# BVG renderer repair V16 - 2026-12-03

Compact fourth MRT and matched-control contact attribution. V12 remains preferred overall; V16 is a lower-storage experimental alternative to V15, not production qualified.

## Compact geometric attachment
Optional --compact-plane / --bvg-compact-plane requires raster-plane and inherits its prerequisites. New mapped/unmapped fused shaders write depth slopes scaled by 1024 into RGBA16_Float, zero reserved channel and validity flag. Shadow resolve decodes via exact power-of-two scale under policy 5. Vulkan recognizes distinct shader variants and enforces fourth-target format ABI. FP32 policy 4 remains selectable. No extra vertex fields. Audit accepts both encodings and rejects invalid/nonfinite data.

| Metric | V15 720p | V16 720p | V15 1080p | V16 1080p |
|---|---:|---:|---:|---:|
| Fourth attachment MiB |14.0625|7.03125|31.640625|15.8203125|
| Median GPU summed-pass ms |7.735280|7.385696|11.031520|10.771520|
| p99 GPU summed-pass ms |8.622785|9.046164|11.622975|12.334825|
| BVG checks passed |61/68|61/68|62/71|62/71|
| Sampled interval failures |0/24|0/24|0/24|0/24|
| Max sampled normal error deg |.403280|.403280|.538669|.538669|
| Invalid raster attachment pixels |0|0|0|0|

13 existing output/input buffers byte-identical between V15 and V16 at each resolution (camera, planes0-4, sun and point depth, emission, light records, visibility, display, glass HDR). Fourth attachment itself is quantized: max observed absolute slope error 1.6927719e-5 / 1.7881393e-6; mismatch versus CPU round-to-nearest encoding 226384 / 16730 components, no nonfinite values. Do not claim exact slope encoding or a general error bound from this experiment. Sampled source normals and visibility intervals unchanged. 720p timing gates pass, 1080p median and p99 fail; p99 worsens at both sizes, single-run medians are not an assured performance gain. Peak sampled temperature 63.63/64.72C; first 1080p preflight deferred because utilization 34%, second ran successfully. No threshold relaxation or baseline promotion.

## Contact attribution (not a repair yet)
New bvg contact-attribution replays LFX-006 triplets using matched V12 GI-on/GI-zero 1080p controls. Transfer to V16 only if HDR and sun visibility are identical for all three pixels, all in near page, and input hashes/camera match. Demodulated luminance decomposition identifies direct-dominated (>=80% of positive contrast), GI-dominated (>=80%), or mixed. This is diagnostic, not proof of wrong shadows, nor a room-only mask.

Of 2292 V16 contact review pixels, 514 are far-page (excluded from transfer), 1778 matched near-page: 863 direct-dominated, 587 GI-dominated, 328 mixed, zero unmatched. Direct and GI defects must be investigated independently; classify actual asset/receiver/occluder, test point-light visibility against source triangles and reuse primitive slopes, then audit GI contact transport. Do not simply darken suspicious pixels.

Evidence: v16_compact_plane_{720p,1080p}, v16_sun_tap_oracle_{720p,1080p}.json, v16_raster_normal_audit_{720p,1080p}.json, v16_contact_attribution_verified_1080p.json under artifacts/visual_guardian. Pre-edit checkpoint artifacts/bvg_v16_compact_plane_checkpoint. Release capture build and shader checks pass; no commit/push, full native suite, or non-Vulkan qualification. Existing MSBuild warning persists.
