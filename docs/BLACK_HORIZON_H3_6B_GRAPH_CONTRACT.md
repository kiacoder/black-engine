# Black-Horizon H3.6B-003 — FrameGraph weather pass declaration (2026-11-23)

**State: implemented and CPU-tested FrameGraph declaration only. NOT a native GPU weather pass.** Existing renderer remains unchanged, uncommitted source preserved.

## Implementation

- `engine/black_horizon_weather_graph.h/.cpp`: isolated `black_horizon_weather_graph` library depending on `black_frame_graph` (avoids introducing FrameGraph dependency into the backend-neutral `black_horizon` CPU weather contracts).
- `AddWeatherHdrGraphV1` adds one transient RGBA16F weather output and two passes: (1) weather composite reads Scene HDR and sampled Scene D32 depth and writes weather HDR; (2) tone-map reads weather HDR and writes the imported swapchain. The weather composite depends on the original Scene pass, and the framegraph compiler inserts the relevant resource transitions and hazard dependencies.
- `WeatherGpuRequirementsV1` must explicitly confirm sampled D32, sampled RGBA16F, dual sampled-texture bind, and depth-to-ShaderRead transition. Default capabilities are all **false**. Invalid inputs and missing capabilities fail *before graph mutation*. This does NOT perform capability discovery or assert that any RHI backend supports these operations.
- This FrameGraph declaration alone does not create any native SRV, weather shader, weather texture allocation or renderer integration flag. **Subsequent H3.6B-004 work implemented and GPU-verified native sampled D32 on D3D12/Vulkan**, but actual multi-texture HDR weather drawing is still missing. See [sampled D32](BLACK_HORIZON_H3_6B_SAMPLED_DEPTH.md).

## Verification

- `tests/black_horizon_weather_graph_tests.cpp`: tested unsupported caps fail closed without mutation, invalid handles/dimensions fail, positive synthetic capability profile compiles, exact pass ordering, depth/color transitions, transient HDR output, and legacy no-weather graph preservation.
- Debug **7/7** and Release **7/7** focused CPU/FrameGraph CTests pass including `black_horizon_weather_graph`, `black_horizon_weather_composition`, `black_horizon_weather_foundation`, `black_horizon_atmosphere`, `black_horizon`, `scene`, and `frame_graph`.

## Next gate

- Native D3D12 and Vulkan sampled D32 creation, transitions, and single-texture GPU readback are now **completed and verified in H3.6B-004**. Additional multi-texture HDR+depth weather shader integration and lifetime stress remain open.
- Bind Scene HDR + true Scene depth to a dedicated weather shader that matches the CPU oracle. Use separate output HDR texture. Verify D3D12/Vulkan parity against GPU captures before enabling for users.
- Preserve the existing H3.6A.1 path until visually acceptable output replaces it. Do not commit, push, reset or clean the worktree without approval.
