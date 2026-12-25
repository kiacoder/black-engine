# BEP-001 — Offline DirectX shader bytecode and startup telemetry

**Current storage (2026-12-25):** The native offline DXBC table is distributed as
[deterministic compressed bytecode](../engine/shaders/generated/black_d3d12_builtin_bytecode.zip).
CMake materializes its exact header inside the build directory and verifies its
SHA-256 before compiling either consumer. It needs no runtime extraction,
external storage, Python or shader compiler for normal native builds.
Use `python tools/compile_d3d12_builtin_bytecode.py --check-archive` for the
published archive's source manifest and DXBC container integrity; `--check`
also requires exact coverage of the current shader sources. Regeneration
still uses `--write` and optional exact-source `--reuse-existing`. At the
storage migration checkpoint, 110 published entries are intact, but only
106 of 125 current sources exactly match; other sources continue using the
existing runtime compiler fallback until the offline table is regenerated.
The historical report below describes the original uncompressed representation.
The exact 17,674,079-byte header was replaced by a 1,363,377-byte archive
(16,310,702 fewer checkout bytes), verified byte-for-byte against the prior
Git object. This reduces current checkout weight, not existing history size.

The 226 standalone Vulkan SPIR-V files and matching generated headers still
represent intentional offline build inputs plus duplicate maintenance
artifacts; `python tools/shaders/check_spirv_repository.py` verifies every pair
(9,748,052 binary bytes; 27,420,035 header bytes). Their storage migration
requires preserving independent native/maintenance entry points. Do not
remove an artifact merely to reduce a line count. Existing research PDFs
and fixtures retain their historical provenance; moving them to external
storage or rewriting public history requires a separate maintenance decision.



**BEP-001 / BEP-00+01 implementation (2026-11-26):** Source audit correction: D3D12 already implements persistent graphics ID3D12PipelineLibrary (and Vulkan has pipeline cache); do not duplicate them. D3D12 current graphics PSO hash omits some state (e.g. raster/blend/input/root signature), library runtime validates descriptors and misses fall back; future audit canonical full key/atomic save/compute library. Added tools/compile_d3d12_builtin_bytecode.py Windows D3DCompiler_47 offline compiler using same source name, entry/profile, strictness flag, no macros/includes, checked DXBC container length; 39 HLSL variants from shader headers compiled and published atomically in engine/shaders/generated/black_d3d12_builtin_bytecode.h (4,037,206 bytes generated C++ text). Source snapshots and SHA256 manifest; runtime exact source length/memcmp + stage/profile/entry match, D3DCreateBlob copies embedded bytes, unknown/edited source uses original D3DCompile. Opt-in BLACK_ENGINE_D3D12_OFFLINE_SHADERS=1; BLACK_ENGINE_D3D12_VERIFY_OFFLINE_SHADERS=1 compares bytecode against online compiler exactly and fails on mismatch. No custom compiler/dependency installs. Default unchanged. Base renderer inline VS/PS/compute not covered yet; add incremental generation later. Offline compile measured kPlanetaryClean 22531.6ms, universal weather 54634ms, combined experimental7350.1ms, geometry hierarchy63.3ms/leaf59.7ms/LOD24.7ms, atmosphere/background137.1ms, multiscatter368.3ms; compile cost moved to build generation, not proven init gain yet. New device lifetime ShaderStartupStatsV1/RendererDiagnostics.shaderStartup with offline hits/lookup ns, online compile calls/ns, exact verifications, graphics library hits/lookup ns, graphics and compute PSO create counts/ns; other backends return zero/uninstrumented. Source identity sync PASS (39), generator exit0, diff check PASS. New focused native test covers all table entries, online bytecode equality of vertex/material/planetary/compute, stale source and flag fallback. Release build (rhi_d3d12_shader_startup_tests, renderer_h36b_weather_live_tests, black_mesh_hzb_gpu_tests, black_engine) and four targeted tests with offline flag initiated PID10552; native results pending. Initial multi-file patch aborted before writes due mixed CRLF/LF anchor mismatch; corrected anchor handling. 167 registered target. No frame-rate change claim, no quality change, no commit/push/reset/clean. Next: verify native results, controlled whole-renderer startup A/B with same adapter and full frame output checks, incremental compile inventory for inline shader sources, then independent geometry-only profiling and frame graph instrumentation.


**BEP-001 final verification (2026-11-26):** Release engine and all targeted targets built; PID10552 exit0, 4/4 CTest PASS (26.82s). GPU HZB geometry .53s, source manifest sync .14s, native D3D12 deferred weather test 3.55s, startup verification 22.57s. RTX4060 Laptop GPU: all 39 built-in shader identities hit with zero online compiles, cumulative lookup+blob allocation/copy 1.0472ms. Exact DXBC byte equality verified for normal-mapped PBR vertex (5.8352ms online vs .0015ms lookup), material pixel (22.4265 vs .0017ms), clean planetary pixel (21922.1 vs .0157ms), and compute (35.1432 vs .1578ms); edited-source fallback and disable flag passed. Native deferred pipeline test with opt-in: init538.709ms, clean pipeline1.2259ms, first universal fallback11.8635ms; exact RGBA clean/experimental/universal switches and resize pass. Previous BC008 run init23965.3ms, clean23231.6ms, universal76645.2ms; historical comparison, not controlled same-session cold/warm A/B, PSO cache warmth may affect results. 167 registered target. No FPS or HDR equivalence claim, default still opt-in; add launcher opt-in and controlled startup A/B, audit PSO keys, then BEP-02/03 geometry and CPU profiling. No commit/push.
