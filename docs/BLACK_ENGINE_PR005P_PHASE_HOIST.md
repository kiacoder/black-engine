# PR005-P — ray-invariant atmosphere phase hoisting experiment
Date: 2026-11-28
Status: evaluated, rejected, original PR005-O shader restored.

Vulkan-only candidate hoisted normalized atmospheric Sun direction and Rayleigh/Mie phase values into combinedShell, passed as vec3/vec2 through combinedClear and combinedCloud to combinedStep. No sample counts, positions, extinction, fog, cloud or LUT lookup equations changed. HLSL identities unchanged. Candidate modified only tools/compile_aerial_planetary_shader.py, regenerated base and all joint solar GLSL/SPIR-V variants. All 81 DXBC identities verified. Release candidate build passed.

Quality: cross-build PR005-O baseline vs candidate nativejointdensity fixture, 3 coverages x 3 poses x 2 resolutions (161x91 and 1920x1080): 18/18 byte-exact HDR. Second native candidate capture B2 9/9 and repeat baseline A2 9/9 match original A capture by SHA256. No tolerance changes. These results are fixture-specific and do not resolve prior intermittent Vulkan replay issue.

Performance: A/B/B/A process order, 2 runs per coverage per process, 12 serial-matched GPU samples/run (4 warm, 6 drain). 288 total measured samples, 144 per variant. First A overlapped CPU shader build; subsequent runs were sequential. Median of four per-run weather p50 values:
| Coverage | A original ms | B candidate ms | Change |
|---|---:|---:|---:|
| .25 | 44.4735 | 45.55335 | +2.43% |
| .65 | 56.40315 | 60.70465 | +7.63% |
| 1.0 | 55.34875 | 56.68865 | +2.42% |
Clock/runtime variation is visible (one full-coverage run ~39ms on each variant); no demonstrated benefit. Medium coverage worsened in both batches. Possible extra live registers or compiler already hoisting invariant work; not profiled, not a proven cause.

Decision: reject candidate; surgical reversal of generator change and regenerate original shaders. No prior work removed. Logs build/pratm17-{A,B,B2,A2}-nativejointdensity1080p.log; HDR files build/pratm17-hdr. Baseline saved in build/Release/renderer_mixed_local_light_benchmark_pratm16_baseline.exe. Next PR005-Q profile atmosphere LUT lookup geometry and reuse shared sample parameters without altering lookup coordinates or integration. Keep strict cross-build acceptance; no commit/push.

Rollback verification: restored Release build and shader sync, 81 DXBC identities, git diff --check passed. Strict 161x91 cross-build replay failed 5/9 exact initially and 6/9 on repeat; max RGB abs .000488281 (155–506 differing RGB values per failed capture); saved untouched baseline replay 9/9 exact. Verified each of the six regenerated GLSL source byte sequences and all six SPIR-V byte sequences is present verbatim in both saved baseline and rebuilt executable. Thus shader restoration is verified, but the rebuilt-executable replay mismatch remains unexplained; do not call strict validation clean. No tolerance changes. Next prioritize strict Vulkan replay diagnosis (actual shader-read uniforms and FP32 intermediates) alongside LUT reuse; preserve baseline. 
