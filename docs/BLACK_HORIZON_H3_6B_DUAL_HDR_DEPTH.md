# Black-Horizon H3.6B-005 — Native dual HDR+D32 fog shader (2026-11-23)

**Status: native D3D12/Vulkan GPU computation and HDR readback implemented, experimentally verified against the CPU oracle. NOT integrated into the interactive renderer. NO scene-wide fog or cloud quality claims.** Code remains local and uncommitted.

## Implementation

- New canonical `kWeatherDualHdrDepthPixelHlsl` and `kWeatherDualHdrDepthPixelGlsl` in `engine/shaders/black_horizon_sampled_sources.h`. Source is a *constant-source homogeneous-fog reference* with 3 declared fragment resources: RGBA16F HDR scene at t3/set0-b3, 256-byte weather parameters at b5/set0-b5, and ShaderRead D32 depth at t7/set0-b7. The fog formula is `T=exp(-density*max(min(axialDepth,maxDistance)-start,0))`, `L=T*HDR+(1-T)*fogSource`. Forward-Z axial depth uses `n*f/(f-z*(f-n))`.
- GLsl compiled/validated by first-party `tools/compile_weather_dual_shader.py` into `engine/shaders/black_horizon_weather_dual.frag`, `.spv`, and `generated/black_horizon_weather_dual_frag.h`. Build-time Vulkan RHI source whitelist recognizes exact canonical GLSL only. `--check` ensures no stale source/SPIR-V drift; added to CTest as `black_horizon_weather_dual_shader_sync`.
- `tests/black_horizon_weather_dual_gpu_test.h` runs an actual offscreen GPU test through the existing native RHI: clear an RGBA16F HDR source to `(4, .75, .1)`, clear or render geometry depth into a separate sampled D32 texture, transition both inputs to ShaderRead, sample both in the same draw with a real UBO, write another RGBA16F render target, copy its 16-bit float pixels to a GPU readback buffer, and compare the decoded half-floats to `EvaluateWeatherHdrReferenceV1`. Resource destruction occurs after submission fence completion.
- Both `rhi_d3d12_tests.cpp` and `rhi_vulkan_tests.cpp` invoke the shared GPU oracle when the hardware advertises sampled D32. Unsupported adapters skip with an explicit capability gate, not fake success.

## Hardware evidence

Test device: NVIDIA GeForce RTX 4060 Laptop GPU.

| Case | GPU RGB (D3D12 and Vulkan) | CPU RGB (homogeneous fog reference) |
|---|---|---|
| Cleared depth=1, 101 m background | (0.45801, 0.33594, 0.51367) | (0.45822, 0.33603, 0.51397) |
| Rendered triangle depth=0, 1 m | (3.90430, 0.73877, 0.11108) | (3.90494, 0.73889, 0.11111) |

The pixel values are **actual RGBA16F HDR GPU buffer readback**, not UI presentation or CPU-generated imagery. The >1.0 red channel confirms the HDR target is not clamped to LDR.

Vulkan full Release RHI CTest passed. D3D12 **GPU assertions passed**, but its full Release wrapper intermittently terminated with a known teardown access violation (first two runs). Direct native executable with GPU probe enabled exited 0, and a later CTest with the probe enabled passed. A temporary diagnostic skip was used to isolate this behavior and was **removed**. This is a known runtime flake, **not** evidence of globally clean D3D12 teardown.

## Hard limits

- Uses constant UV `(0.5,0.5)` to sample a single deterministic ray and draws a test triangle. This is **not** world-space per-pixel camera-ray reconstruction or an in-engine full-screen weather pass.
- Homogeneous fog only, constant in-scattering source and axial perspective distance; no oblique-ray correction, world-space height, bounded region GPU integration, sky classification, shadowing, 3D clouds, animated weather, camera motion or dynamic provider dispatch.
- No new visual capture or runtime quality acceptance, no production renderer enable flag, no completed cross-backend frame blending.
- Full-engine CTest and Debug GPU regression results have not been claimed for the H3.6B-005 shader.

## Next gate: H3.6B-006

Implement *per-pixel* camera-ray and forward-Z reconstruction with explicit sky/opaque classification; make shader parameters derive from validated Scene weather and Camera state, not fixed test values. Add opt-in full-screen renderer pass after pre-weather HDR Scene+depth and before tone mapping, with a distinct weather HDR target. Validate object-edge, distant geometry, sky boundary, off-axis camera, moving camera, overlapping fog and D3D12/Vulkan pixel parity against the CPU reference; inspect actual GPU captures. Preserve original H3.6A renderer path until new visuals pass acceptance.

No commit, push, reset, clean, or unrelated process termination.

## Final integration verification

Following a fresh CMake configure, the full Release `ALL_BUILD` completed successfully (existing nonfatal warnings). Release focused H3.6B CPU/FrameGraph + shader-SPIR-V parity CTests passed **8/8**. The final combined native Release RHI CTests passed **2/2**: D3D12 13.00 sec and Vulkan 15.20 sec, with the new dual-input shader active on both. D3D12 intermittent shutdown failure was reproduced on earlier wrapper attempts; the executable exited 0 on direct invocation, and later CTest runs returned cleanly. There is no evidence that the teardown flake is permanently fixed. No complete CTest sweep or Debug H3.6B-005 GPU run is claimed.
