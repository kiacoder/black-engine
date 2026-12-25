# H3.6B-006 slice 2 — First opt-in live scene-depth HDR weather pass

**2026-11-23 — local/uncommitted.** This is a functioning D3D12/Vulkan *experimental* per-pixel homogeneous fog pass integrated into Black Engine's interactive Renderer; **not** final physically based volumetric weather.

## Launch and controls

From your Black Engine repository root, double-click `run-black-horizon-h36b.cmd` for D3D12, or run `run-black-horizon-h36b.cmd vulkan` for Vulkan. This launcher sets `BLACK_ENGINE_DEMO=horizon`, `BLACK_ENGINE_HDR_SCENE=1`, `BLACK_ENGINE_FRAME_GRAPH=1`, `BLACK_ENGINE_BLACK_HORIZON=1` and `BLACK_ENGINE_H36B_FOG=1`. It disables the earlier independent `BLACK_ENGINE_HEIGHT_FOG` / `BLACK_ENGINE_VOLUMETRIC_CLOUDS` prototype effects, preventing unintentional double fog. The original `run-black-horizon.cmd` is untouched.

When `BLACK_ENGINE_H36B_FOG` is unset, the prior renderer and tone-map path remain unchanged. The opt-in refuses initialization without HDR Scene and hardware sampled-D32 support.

## Implementation

- `engine/renderer.cpp`: opt-in weather shader/pipeline, a separate persistent RGBA16F weather output and matching D32 depth attachment, and real `FrameGraphExecution` schedule: scene HDR/D32 depth write -> HDR/depth ShaderRead + weather HDR write -> weather HDR ShaderRead + tone map to swapchain. Avoids read/write feedback. Returns original scene depth to DepthAttachment before swapchain composite for established backend API contract.
- `Scene::WeatherV1` now participates in renderer environment-only revision classification without needlessly rebuilding meshes. The live adapter accepts at most one enabled, unbounded, physical, homogeneous exponential fog layer (`fog.height.exp`, falloff 0), rejects unsupported non-no-op cloud models and unsupported provider/volume shapes. A lack of authored fog layers uses a **development-only** fallback density of `0.006/m` (the user opts in to the effect), 100m max range.
- Camera view basis and near/far values are extracted from the engine's actual `View` and `PerspectiveFovRH` matrices, packed with a 256-byte weather UBO (fog/sky source, forward/right/up, aspect and FOV). GPU UBOs rotate across three HostVisible slots and are updated only after their previous submission fence completes. No per-frame mapped buffer overwrite of in-flight GPU reads.
- `Resize` fence-safely retires/recreates weather HDR and weather-depth targets. Existing transient HDR allocator behavior remains intact.
- `tests/renderer_h36b_weather_live_tests.cpp` exercises real hidden-window renderer draw/readback with the opt-in path, actual geometry and depth, 4 frames per view, camera movement (z=3 to z=6), resize 640x480 -> 480x320, and a later Scene weather revision. Registered as isolated D3D12 and Vulkan CTests.

## Measured real GPU screen pixels, RTX 4060, Release

Both APIs reported identical swapchain RGB values:

| Step | Foreground center RGB | Background/sky RGB |
|---|---|---|
| Camera z=3, 640x480 | 198,126,71 | 87,113,141 |
| Camera z=6, 640x480 | 193,124,86 | 87,113,141 |
| Resize 480x320, camera z=6 | 193,124,86 | 87,113,141 |

Moving back increases foreground fog, and resizing preserves the effect. Clearing the Scene weather layer changes the sky to the lower-density development fallback. This is actual render-swapchain readback, not a simulated screenshot.

Both live weather CTests passed **2/2 Release**, and a broader seven-test suite including the legacy D3D12/Vulkan HDR renderer, shader/SPIR-V synchronization, FrameGraph and Scene tests passed **7/7 Release** before the strengthened weather-revision check. The strengthened live tests passed again **2/2**. The test harness uses no offscreen image-generation substitutes.

## Open limitations and risks

1. Uses the H3.6B per-pixel *homogeneous* fog shader, with constant HDR in-scattering source. Real height gradients, bounded fog volumes, cloud density, multiple scattering, shadowing and authored weather quality tiers remain unimplemented.
2. **Superseded in H3.6B-007:** the opt-in path now uses explicit opaque coverage stored in Scene HDR alpha, preserving alpha=0 in the sky/background pass while opaque mesh shaders write alpha=1. An independent translucent-material coverage policy is still missing. See [H3.6B-007](BLACK_HORIZON_H3_6B_SKY_COVERAGE.md).
3. This prototype applies the fog approximation over existing atmosphere background radiance, which can produce visually undesirable double scattering. The original H3.6A atmosphere is preserved; the new standalone launcher disables only older environment fog/cloud flags.
4. Supports only the scene's forward-Z RH perspective projection as encoded by `PerspectiveFovRH`, native D3D12 and Vulkan. Other backends explicitly do not opt in. Animated camera and resize paths are GPU-tested, but production-scale smoke/benchmarking, actual interactive screenshot review, multiple weather layers, translucent surfaces and visual signoff remain pending.
5. **Independent earlier D3D12 RHI monolithic test occasionally crashes during teardown** after passing GPU oracle assertions. That reliability issue remains open and is NOT fixed by this milestone. The new *live renderer* D3D12/Vulkan tests are separately passing.

## Next

Capture actual interactive demo images and GPU frame traces, reject the depth=1 sky ambiguity via coverage mask, allow multiple physical fog layers/height fog correctly, derive source lighting from Scene Sun/atmosphere, and check frame pacing and resize/resource retirement under long camera flights. Keep the original renderer as the default until both API visuals pass.

**No commit, push, reset, clean or unrelated process termination.**
