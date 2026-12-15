# BVG repair V3 — conservative raster submission and pacing forensics
2026-12-02. Experimental Station 04 Vulkan capture; no production promotion.

## Accepted changes
- engine/black_bvg_frustum.h: homogeneous clip-space AABB support rejection using row-vector WVP, Vulkan/D3D depth [0,1], conservative FP32 error margin, fail-open invalid input. Optional --frustum applies to main geometry, diagnostic forward, emission and reflected draws; static shadow and glass submissions unchanged. frustum.csv records per-frame rejected draw/triangle counts; reflection counts include both prepass and shaded pass.
- CPU test black_bvg_frustum: 100,000 randomized boxes, 89,927 rejected, zero disagreement with independently enumerated corner clip tests; explicit inside, outside, behind, near-plane crossing and NaN cases.
- BVG timing forensics identifies correlated multi-pass slowdowns and localized/mixed spikes without excluding any timing sample. Required timing CSVs now need all 80 sequential frame IDs and positive measured pass durations. 30 checker + 14 standalone tests passed including archived replay; five targeted CTests passed.

## Measured native results
| Candidate | Checks | Median sum ms | p99 ms | p99/median |
|---|---:|---:|---:|---:|
| boundary_gi_narrow_720p (previous) | 59/60 | 9.634448 | 9.960275 | 1.033915 |
| clear_face_720p (rejected) | 57/60 | 9.618496 | 28.322661 | 2.945721 |
| spirv_opt_720p (rejected overall) | 59/60 | 9.574064 | 10.073518 | 1.051240 |
| frustum_720p | 59/60 | 9.241104 | 10.212377 | 1.102963 |
| boundary_gi_final_1080p (previous) | 61/63 | 13.602912 | 20.029215 | 1.472556 |
| spirv_opt_1080p (rejected) | 60/63 | 13.819056 | 44.322565 | 3.201435 |
| frustum_1080p | 60/63 | 13.049520 | 27.839358 | 2.135405 |

48 measured frames per run. Historical unpaired measurements; performance varies with GPU state. Both frustum runs remove median 45/117 main draws and 492,995/2,635,722 triangles per main, forward and emission pass, plus 6 reflection submissions / 107,946 triangles across both reflection passes. Eight compared final buffers are byte-identical to matched repair_v2 references at both resolutions (G-buffer 3 planes, HDR, emission, planar, glass HDR, display). All nonperformance checks pass. 1080p filmic image inspected; same remaining visual limitations. 720p peak 73.84C; 1080p peak 73.01C.

## Rejected experiments and pacing
Promoting empty narrow lists to clear visibility at runtime preserves output but did not deliver dependable performance. Compiler -O shrinks main SPIR-V 61,424 to 45,732 bytes and preserves final display/depth at 720p, but introduces small HDR rounding differences (max scaled 7.887e-7) and did not improve 1080p timings. Both reverted; source copies in artifacts/bvg_clear_face_checkpoint. No benchmark thresholds changed.
Forensics on clear_face and frustum_1080p identifies frames 70 and 71 as correlated slowdowns. For frustum_1080p, frame 71 all nine timed passes slow simultaneously, sum 30.116384 ms. This pattern alone does not establish cause. These frames coincide with motion readbacks; investigate with a paired non-instrumented timing run and telemetry, not by dropping slow frames.

## Run
.\bvg.cmd capture --resolution 720p --boundary-gi --frustum --temporal --motion --output artifacts/visual_guardian/new_run

Remaining: 720p median gap .907771 ms; 1080p median, p99 and pacing fail. Consider extending RHI MRT contract beyond two targets to fuse emission with geometry, but requires explicit ABI/backend validation. Static GI still dominant. Exact geometry intersection auditing pending. No commit/push. Existing unrelated build/line-ending warnings remain. Source distribution not repackaged in this iteration.
