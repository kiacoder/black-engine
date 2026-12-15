# BVG repair V2 — boundary GI acceleration
2026-12-02. Capture-only Vulkan optimization, not production renderer promotion.

## Diagnosis
Archived 1080p depth reconstruction: 1,985,963 pixels within the padded probe domain; 1,627,996 outside the unpadded grid (78.51% of image), 1,622,465 single-face boundary pixels. Original shader discards ordinary visibility certificates at edges. 9,093,538 weighted unknown rays; 213,140 full-BVH fallback rays. Most boundary surfaces are authored 10mm outside the grid. Reconstructed biased origins of 1,619,772 single-face receivers (99.834%) are in the 6–8.8mm shell. CPU reconstruction is not an instrumented native coverage count.

## Implementation
tools/pack_bvg_boundary_gi.py constructs per-face/subcell/probe leaf subsets using FP64 swept-box interval tests against expanded triangle bounds. The original validated GIW5 bytes, probes, visibility certificates and traversal remain unchanged; optional appendage contains 5,632 face cells / 45,056 rays. Actual biased origin must lie in the appropriate face shell; multi-face and out-of-shell receivers use original traversal. The loader verifies source-prefix equality, header and shell-version marker, bias bound, offsets, count bounds and sorted subset membership. This is structural validation, not a proof of arbitrary offline content. The original finite-precision intersection tolerances remain. Wide and narrow CPU tests each compare 40,000 independently sampled FP64 rays, including endpoints, tangential corners and padded bounds; zero disagreements (4,203 and 4,214 blocked respectively).

Final narrow appendage: 37,658 empty lists, 406 fallback entries, 84,265 leaf references, 20,062,508 bytes total, 697,524 bytes overhead over 19,364,984-byte base. Wide variant: 17,929 empty lists, 278,225 leaf references. Final field header includes 8800 micrometre marker. Generated field is kept beside tight.field in local analysis assets. Packer requires NumPy and Numba. Verify tool: tools/verify_bvg_boundary_gi.py.

## Native results (48 measured frames per run)
| Capture | Gate | Sum of pass medians ms | p99 ms | Notes |
|---|---:|---:|---:|---|
| repair_v2_720p | 54/56 | 10.968016 | 11.970863 | Historical reference |
| boundary_gi_720p | 58/60 | 9.870976 | 10.764718 | Wide shell |
| boundary_gi_narrow_720p | 59/60 | 9.634448 | 9.960275 | Narrow shell |
| boundary_gi_hoist_720p | 58/60 | 9.701888 | 10.894948 | Rejected hoist |
| repair_v2_1080p | 56/59 | 16.306064 | 45.751285 | Historical reference |
| boundary_gi_final_1080p | 61/63 | 13.602912 | 20.029215 | Narrow shell, versioned header |

720p wide/narrow final opaque HDR, planar HDR, glass HDR and display byte-identical to matched repair_v2 reference. Final 1080p additionally all three G-buffer planes byte-identical; inspected actual filmic image. All visual, temporal, motion, regression and cross-resolution checks pass. 720p narrow p99 passes, 1080p pacing ratio 1.472556 passes (prior 2.806089); no spikes above 2x median in these two runs. Historical comparison is not a controlled paired A/B benchmark; clocks and other GPU load can affect timing. No end-to-end FPS claim. Final 1080p peak 70C. Final header version change tested at 1080p, not rerun at 720p. Four targeted CTests passed and Release shader/build succeeded. Existing unrelated build/line-ending warnings remain.

## Status
Enable explicitly via .\\bvg.cmd capture --boundary-gi --resolution 720p --temporal --motion --output artifacts/visual_guardian/new_run
No default change, no thresholds relaxed, no commit/push. Rejected hoist source and wide candidate retained under artifacts/bvg_boundary_checkpoint. Remaining: 720p median, 1080p median and p99 budgets; independent conservative proof beyond sampled rays, paired timing repeatability, general receiver domains, exact geometry intersections and remaining visual realism. Evidence under artifacts/visual_guardian/boundary_gi_*.
