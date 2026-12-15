# BVG V29 - 2026-12-04

Pre-traversal cost classifier groups archived fallback receiver IDs using GIW8 subcell, unresolved certificate ray count, full BVH sentinel count, BFR1 fine child candidate count and boundary class. No post-traversal counts are used to order the queue. Actual archived traversal membership is supplied as an oracle, not inferred from live G-buffer. The features reconstruct world positions in FP64, ignore the narrow edge certificate, and are not an independent bit-exact receiver classifier. Six V27 trace SHA-256 values and depth inputs verified against passing audits; field and BFR1 fingerprints verified against refinement manifest.

| View | Fine queue | Row node slots / raster | Cell | Cost | Hybrid |
|---|---:|---:|---:|---:|---:|
| main1080 |139358|1.0541|.6627|.6481|.6323|
| side720 |41598|.9047|.5239|.4875|.4772|
| close720 |49168|1.0258|.6508|.6229|.6129|

Reference hybrid ratios .6475/.5010/.6232. All six full-BVH call counts match per receiver: 460248 receiver-mode observations. Hybrid sort is deterministic stable lexicographic edge/full-count/bounded-candidates-per-32/cell/original-ID. No sort tuning from actual per-pixel node counts; policy comparisons are on these six captures only, not a held-out prospective evaluation. The 8x4 raster proxy is not measured warp utilization; independent node and triangle slot maxima cannot be added as timing.

Four unit tests pass: sentinel and certificate, clamped edge, stable permutation, refined child. CTest registration added. Evidence artifacts/visual_guardian/v29_queue_classify.json. Source tools/bvg_queue_classify.py, tools/test_bvg_queue_classify.py. V30 native replay evaluates hybrid versus row-major, not integrated GPU classification or queue creation.
