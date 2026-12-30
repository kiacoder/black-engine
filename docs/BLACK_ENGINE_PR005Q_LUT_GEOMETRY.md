# PR005-Q — atmospheric LUT geometry reuse
Date: 2026-11-28
Status: experimental candidate rejected; original generator restored.

Vulkan joint combinedStep candidate reused its existing sample radius in the transmittance lookup, shared dot(position,direction) and dot(position,position) across top and ground sphere intersections, and retained original lookup coordinates and integration weights. Non-joint callers and HLSL unchanged. No resolution, sample count or LUT changes. Source generation and candidate Release build passed; all 81 offline DXBC identities synchronized.

Quality: candidate exact cross-build RGBA16F 18/18 (9 at 161x91, 9 at 1920x1080). Repeat candidate B2 native 9/9 and both baseline repeats A1/A2 native 9/9 match the saved PR005-O reference by SHA256. No quality tolerance changes.

Timing: native Vulkan 1080p, process order B/A/A/B, two runs per coverage per process, 12 serial-matched GPU samples/run (288 total). Median of four run medians:
| Coverage | Original weather ms | Candidate weather ms | Change |
|---|---:|---:|---:|
| 25% | 46.47095 | 47.14625 | +1.45% |
| 65% | 58.3412 | 61.48415 | +5.39% |
| 100% | 58.1326 | 58.29335 | +0.28% |
Timing variance is substantial; no demonstrated gain. Candidate removed surgically and all six joint GLSL variants regenerated. No prior work removed. Do not claim a hardware-level cause without profiling. Logs build/pratm18-{A1,A2,B,B2}-nativejointdensity1080p.log, captures build/pratm18-hdr. Baseline retained.

Next: PR005-R prioritize exact empty-medium transport specialization (skip only when proven no extinction/source), or profile actual costly instructions before adding further register pressure. PR005-S strict Vulkan replay diagnosis remains open.

**2026-11-28 PR005-Q closeout:** Vulkan LUT geometry reuse candidate exact cross-build HDR18/18; repeat native candidate9/9, both baseline repeats9/9 exact. Native1080p B/A/A/B 288 matched samples, median weather ms original/candidate .25 46.471/47.146 (+1.45%), .65 58.341/61.484 (+5.39%), full 58.133/58.293 (+0.28%). Mixed and variable; rejected, surgically restored original generator. Release rebuild, all 12 GLSL/SPIR-V artifacts verified embedded verbatim in saved baseline and restored exe, DXBC81 and shader sync/diff check pass. Focused CTest7/7 first pass32.63s. No new strict restored cross-build replay check; known PR005-P Vulkan nondeterminism unresolved. No tolerances changed. Next PR005-R exact empty-medium specialization or actual GPU profiling; PR005-S strict replay investigation. See BLACK_ENGINE_PR005Q_LUT_GEOMETRY.md. No commits/push.

## Interpreting the decision

Each percentage is 100 × (candidate / original − 1). All three displayed medians increased. The 288 samples cover two variants × two processes per variant × three coverages × two runs × 12 samples. This is a rejection of the candidate on the tested workload. The exact-image result does not imply a performance win.
