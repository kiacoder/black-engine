# Visual repair V1 — deferred scene correctness

Date: 2026-12-02. Opt-in diagnostic changes. Production renderer unchanged.

## Native verified repairs
Station 04 v63, 128 lights, 720p, 80 frames per capture. GLB source triangle/normal checks found consistent terrain and tree winding. --repair-winding changes the diagnostic pipeline front-face convention only; baseline and candidate albedo/depth/camera/lights/sun depth are byte-identical. Back-facing shading normals 35037 -> 563; zero RGB geometry pixels 38283 -> 18071; zero RGB with visible sun and back-facing normal 31155 -> 39. Window sample back-facing fractions 79.8756%/92.7329% -> 0%/0.0355%. Remaining dark exterior pixels and residual orientation issues open.
--receiver-bias adds bounded per-tap receiver-plane slope correction from reconstructed positions, with singular/discontinuous gradient fallback. Matched floor ROI mask mean 239.824 -> 255, std 11.090 -> 0, fifth percentile 223 -> 255. Native visibility median 0.075872 ms in candidate. All candidate HDR finite/nonnegative. Actual screenshots and visibility buffers inspected; floor stripes removed in tested region, exterior terrain artifacts remain. New inspect_scene_visual_repair.py --require-repair gate passed on saved capture. Not whole-scene or temporal qualification. Subsequent derivative-control-flow and far-depth handling hardening compiled but requires native rerun.

## Local light occlusion
Implemented opt-in --local-shadows with 1–16 static authored lights (reject moving lights), existing conservative point caster plan, guarded 260x260 faces, fixed 12x8 D32 atlas, 6 faces per light, four-tap plane-corrected sampling. Exact eight-binding Vulkan ABI. Static atlas is generated once; no dynamic update or transparent/masked caster handling. New shader compiled and SPIR-V validated. Native authored-light baseline and local shadow run blocked at 86.8 C, subsequent checks 85.34–86.63 C. No claim of native correctness or performance for this path. Guarded runner artifacts/run_visual_repair.ps1 supports -Slope -Authored -LocalShadows. Previous captures peak sampled 65.21 C.
## Validation
Release build, shader validation, 10 focused CTests passed before final derivative hardening. Visual regression gate passed. No commit/push.
## Open quality backlog
P0: native requalification of final slope shader, point atlas native test, local occlusion geometry and bias, residual terrain shadows, remaining normal errors, remove synthetic lights from visual-demo fixture. P1: actual GI integration, environment lighting/reflections, contact occlusion, emissive materials, glass/transparency, exposure/tonemap, AA, packed terrain detail. P2: material/texture polish. Do not equate oracle parity with photorealism. Require matched rendered captures and visual inspection before declaring repair complete.
Evidence: artifacts/renderer_visual_repair_v1/720p_winding and 720p_slope; original baseline artifacts/renderer_foundations_v6_2/720p_sun-pcf.
