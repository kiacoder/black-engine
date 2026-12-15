# BVG renderer repair V14 - 2026-12-03

Independent projected-mesh directional shadow tap oracle, connected receiver patches and optional shaded-normal fallback. V12 remains the preferred experimental renderer reference. No promotion.

## Independent geometry evidence
New bvg_sun_tap_oracle.py independently projects opaque source triangles into the far sun page and computes nearest depths at exact texel centers. All 384 unique taps from 24 selected 720p receivers match within 2cm; maximum difference 6.329mm. The first run encountered a NumPy integer JSON serialization failure; incomplete evidence was retained separately and never credited. Valid JSON is now serialized before exclusive creation.

Original receiver-triangle mode classifies 48.40% of filter weight; connected mode uses indexed shared edges (up to three hops), seed-plane tolerance 1mm, normal alignment >=.9999, bounded local footprint and unique projected triangle interiors. Close different casters remain ambiguous. Classified weight 78.14% (67.41% clear, 10.73% blocked); unresolved 21.86%. Every sample has some classified weight. Disconnected overlaps, sharp creases, degenerate/ambiguous projected triangles, and empty reports cannot be credited. The interval oracle is a bounded approximation, not an exhaustive physical solar-disk reference. Alpha-cutout omitted. Report pins manifest, source assets, audit and visibility hashes. CLI returns failure for any latest candidate outside its sampled interval (one RGB8 code allowance), missing coverage or raster depth discrepancy. Five new synthetic tests, including fail-closed gate, pass.

## Optional native fallback
--far-plane-normal-fallback requires coherent far plane and intermediate far sun page. If no bounded coherent depth quad exists, use the existing G-buffer shading normal as a finite, capped slope hypothesis. This is not a geometric normal; normal maps may mislead. Added normal texture binding and explicit frame-graph shader-read dependency. Existing modes remain selectable. Reflected path unchanged. Pre-edit checkpoint saved.

| 720p metric | V12 | V13 cap | V13 coherent | V14 fallback |
|---|---:|---:|---:|---:|
| Samples outside connected-patch interval |16|5|3|1|
| Mean interval error |.223087|.043719|.019051|.002313|
| GPU summed-pass median ms |7.322176|7.748736|7.389376|7.337456|
| GPU summed-pass p99 ms |7.816552|8.271527|10.943085|8.540292|
| Bright ridge candidates |1402|1460|1469|1469|
| Dark ridge candidates |2520|2597|2612|2604|
| Sharp boundary candidates |7131|7356|7373|7378|
| Chromatic candidates |10|10|10|10|
| Contact inversion candidates |1211|1294|1306|1318|
| Spike candidates |49|49|50|48|
| Underlit candidates |7|7|7|7|

V14 native Vulkan capture 61/68 checks, all three timing gates pass, peak GPU temperature 63.2C. Eight matched source input buffers byte-identical across captures; 915427 near receivers unchanged, 4753 of 6173 far receivers change; no changes outside receiver domains. Relative to coherent V13, 931 visibility pixels change. Samples (736,256) and (699,293) now inside interval. Remaining (654,233), valley.glb triangle 49831, visibility 137/255 versus interval [150.91,179.38]/255; cliff instance 16 blocks some filter taps. Oracle intentionally returns exit 1. Review masks not uniformly improved; retain V12. Timing single-run summed pass durations, not gameplay FPS.

Release target build, shader generation/SPIR-V validation, 56 BVG selftests (18+19+11+3+5) pass. Fresh V12 flag-off replay was blocked twice by strict GPU utilization preflight (31%,62%, limit 25%); no baseline equivalence or full CTest claim. No new 1080p run, commit, push or threshold relaxation. Existing MSBuild warning persists.

Evidence: artifacts/visual_guardian/v14_sun_tap_oracle_720p.json, v14_connected_sun_tap_oracle_720p.json, v14_final_sun_tap_oracle_720p.json, v14_normal_fallback_720p. Checkpoints artifacts/bvg_v14_tap_oracle_checkpoint and artifacts/bvg_v14_normal_fallback_checkpoint.

Next: accurate raster geometric normals for isolated receivers (avoid normal-map proxy), classify residual review masks, qualify baseline replay and 1080p, then indoor contact transport. Do not trade valid occlusion for brighter terrain.
