# PR005-O: Joint cloud geometry reuse and shader-generation hardening

Date: 2026-11-28
Status: implemented; focused native regression PASS; native-resolution follow-up pending at initial write.

## Changes

- The shared HLSL/GLSL joint-aerial generator now separates planetaryDensityRadial from its planetaryDensityAt wrapper. The actual combinedCloud view loop computes its radial length once per sample, reuses it for curvature-aware altitude and density, and hoists the ray/planet-center dot product outside the 64-sample loop. The altitude arithmetic preserves the original expression grouping. No sample count, resolution, or extinction model changed.
- Sparse, shared-gradient and certified-empty Vulkan generators now modify the radial density implementation rather than only the wrapper. Coherent noise caching is connected to the actual combinedCloud loop as well as the prior planetaryInterval and solar fallback. Earlier PR005-L timing therefore does not establish the performance of the new combinedCloud caching path.
- Fixed shared function extraction to stop at the first function-body opening brace, including compact helpers followed by another function on the same line; added permanent regression assertion to the planetary reference generator. Regenerated validated SPIR-V and HLSL source headers. Offline DXBC compilation reused 79 exact-source identities; two joint shaders recompiled, all 81 published and verified.
- The joint paths remain opt-in; no claim of promotion to production defaults.

## Verification

Release renderer_mixed_local_light_benchmark build PASS. Focused CTest 15/15 PASS on first run in 104.90 s, including 12 native API tests (joint solar, ring, sparse, coherent, gradient, empty) and three shader identity/generation checks. Planetary reference/clean generator check, compact helper extraction regression, and git diff --check PASS. Existing compiler warnings remain.

The original PR005-N native Vulkan 1080p log (pratm15j-vulkan-1080p.log) reports 18/21 byte-exact and three selected 25% coverage captures with max abs 0.000488281 and relative L1 ~2.33e-5. Its accepted replay tolerance is not proof of exact parity. PR005-O regression tests compare paths in the rebuilt executable; there is not yet a controlled pre-O versus post-O HDR and timing A/B. Do not infer a GPU speedup from removed source-level calculations.

Next: native-resolution moving-cloud measurements; retain reproducible pre/post baselines for the next changes; profile combinedStep atmosphere scattering and fog transport, and consider hoisting per-ray phase and normalized Sun constants without changing sample positions or integration weights.


**2026-11-28 PR005-N/O closeout:** PR005-N remains opt-in; native Vulkan 1080p 18/21 byte-exact, all 21 within max abs .000488281, latest weather median 34.8147->34.6547ms (0.46%, not robust). PR005-O radial reuse in actual combinedCloud HLSL/GLSL loop; corrected coherent view-loop integration, hardened compact helper extraction and added regression assertion. Release focused CTest 15/15 first-pass (104.90s); 81 offline DXBC identities, shader generators and diff check pass. Native Vulkan1080p post-O gradient A/B 12/12 exact HDR, 9 selected; toggle/low-sun pass. Six ABBAAB runs per coverage (12 matched samples/run), weather median-of-medians atlas off/on: 25% 42.9000->37.2602ms (-13.15%); 100% 54.4695->41.4865ms (-23.84%). Frame medians 44.1901->37.4110 and 55.9523->42.8411ms. These measure atlas selection in post-O build, not isolated pre/post-O speedup. Baseline executable saved in build/Release/renderer_mixed_local_light_benchmark_pratm16_baseline.exe (SHA256 F45263A4CB0A42A8C21AF0752DBBA49DFADF492C21C1BFA335824FDB52538973). Next PR005-P hoist per-ray atmosphere scattering phases and Sun normalization, preserve arithmetic and compare with saved baseline; unresolved intermittent Vulkan HDR replay remains. See BLACK_ENGINE_PR005O_JOINT_GEOMETRY.md. No commits or pushes.
