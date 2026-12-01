# Black-Horizon H3.6B-006, slice 1: per-pixel perspective HDR fog GPU reference

**2026-11-23 | Local/uncommitted | GPU oracle implemented, interactive renderer NOT integrated.**

## New implementation

- `engine/shaders/black_horizon_weather_per_pixel_sources.h`: paired HLSL/GLSL fragment shaders reading actual RGBA16F scene HDR (slot t3/set 0 binding 3), true forward-Z sampled D32 depth (slot t7/binding 7), and a 256-byte fragment weather UBO (b5/binding 5). Uses integer pixel fetch (`Load` / `texelFetch`) instead of interpolated depth sampling, eliminating depth edge interpolation in this reference.
- For each fragment, derives NDC from pixel center and HDR image dimensions, constructs a normalized perspective camera ray from authored forward/right/up, vertical half-FOV tangent and aspect ratio; converts axial forward-Z depth to world-ray distance by dividing by `dot(ray, forward)`. Uses a finite sky integration horizon and clamps rays to it. Applies constant-source homogeneous single-scattering approximation `HDRout=T*HDRin+(1-T)*source` with `T=exp(-density*max(distance-start,0))`.
- `tools/compile_weather_per_pixel_shader.py` builds/validates canonical `.frag`, `.spv`, generated C++ SPIR-V array; `--check` enforces exact source/SPIR-V agreement at CTest. Vulkan RHI source match now includes the new canonical shader.
- `tests/black_horizon_weather_per_pixel_gpu_test.h` provides an isolated native RTX 4060 oracle on both APIs, invoked from existing `rhi_d3d12_tests.cpp` and `rhi_vulkan_tests.cpp`. It renders a genuine D32 depth triangle or cleared sky, creates HDR input at (4,0.75,0.1), combines both inputs using the actual GPU fragment shader, copies RGBA16F output to readback, decodes half-floats and checks three off-axis pixel positions per depth condition against the independent `EvaluateWeatherHdrReferenceV1` CPU model.
- Uses a valid fog density 0.05 m^-1 (the model forbids >0.05); invalid density 0.20 initially caused the CPU validator to reject the test and was corrected instead of loosening validation.

## Actual native GPU proof

NVIDIA GeForce RTX 4060 Laptop GPU, Release. Both D3D12 and Vulkan oracle outputs agreed with CPU:

| Input depth | Pixel X | GPU red | CPU red |
|---|---:|---:|---:|
| Clear/sky (z=1) | 250 | 0.1746 | 0.1747 |
| Clear/sky (z=1) | 312 | 0.1746 | 0.1747 |
| Clear/sky (z=1) | 374 | 0.1746 | 0.1747 |
| Geometry (z=0) | 250 | 2.4062 | 2.4078 |
| Geometry (z=0) | 312 | 2.4805 | 2.4806 |
| Geometry (z=0) | 374 | 2.4043 | 2.4055 |

Both full native GPU test binaries compile in Release. Vulkan full RHI CTest **PASS**; the D3D12 **GPU pixel oracle PASS** but the full CTest wrapper **FAIL** due to intermittent process teardown access violation, and a subsequent direct executable returned Windows `0xC0000005` (`-1073741819`) despite the per-pixel oracle passing. **Do not report D3D12 overall regression green.** This shutdown reliability issue is open in `KNOWN_FAILURES.md`.

Fresh full Release `ALL_BUILD` **PASS**. Focused H3.6B CPU/FrameGraph + dual/per-pixel shader/SPIR-V parity CTests **9/9 PASS**. Whole-engine CTest and Debug new GPU suite not run in this step.

## Limitations and next engineering gate

- Shader and verification are **test-only**, not wired into `Renderer::Render` or Scene weather configuration. The old H3.6A weather demo remains unchanged. No visual quality approval or actual full-screen in-engine result is claimed.
- Homogeneous/constant-source extinction only. No physical height falloff, local fog shape on GPU, real volumetric clouds, sunlight scattering, animations or production-quality temporal integration.
- **Superseded in H3.6B-007:** sky classification now reads an explicit opaque-coverage marker from the HDR scene alpha rather than guessing from depth=1; GPU far-plane synthetic coverage and real atmospheric sky have been tested on D3D12/Vulkan. See [H3.6B-007](BLACK_HORIZON_H3_6B_SKY_COVERAGE.md). Translucent coverage remains open.
- Test uses fixed, valid camera-basis values and several screen positions. It does not establish moving-camera runtime uniform lifecycle, UV orientation across every backend or genuine sky/world camera response.
- **H3.6B-006 slice 2:** introduce validated camera/Scene uniform packing, separate weather HDR resource and pass, depth ShaderRead transitions and opt-in renderer path, with resize/recreate and 3-frame fence-safe weather UBO ring. Add moving-camera and geometry-edge captures on D3D12/Vulkan, verify sky boundary handling and CPU pixel parity.
- Investigate D3D12 teardown access violation separately using a debugger and resource lifetime instrumentation before accepting overall regressions.

No commit, push, reset, clean, or unrelated process termination. Preserve the uncommitted worktree.
