# Black-Horizon H3.6B-004 — Native sampled D32 (2026-11-23)

**State:** implemented as committed native 2D texture support and hardware tested on THINKCOCO. Does **not** imply that actual weather is rendered by the GPU yet. Source remains local and uncommitted.

## GPU implementation

- **D3D12**: a committed `TextureDesc{Depth32_Float, DepthStencil|Sampled}` uses an `R32_TYPELESS` native resource with `D32_FLOAT` DSV and `R32_FLOAT` SRV. Clear-value format is explicitly D32_FLOAT. ShaderRead resource transitions use existing tracked native barriers. Legacy unsampled D32 remains unchanged.
- **Vulkan**: a committed D32 image with Sampled usage uses a native D32 depth-aspect view and can be bound as sampled Texture2D after the existing ShaderRead transition. Device format features must include depth-attachment use, sampled-image use and linear filtering (the current RHI sampled-image samplers use linear filtering).
- Both backends now implement `IDevice::SupportsSampledDepth32V1()` based on their actual native format-support query; unsupported backends continue to return false. The query is about the **committed single-mip shader-sampled D32** route, not sparse/placed textures or completed fog rendering.
- Both backends refuse sampled D32 textures with multiple mips or Storage usage. The general sampled-texture binding path requires sampled usage, a valid resource and ShaderRead state. TextureCube binding continues to refuse depth.
- The existing `CreatePlacedTexture` path does not claim sampled-D32 support.

## Hardware test

`tests/black_horizon_depth_sampled_rhi_test.h` is called from D3D12 and Vulkan backend regression tests, gated by the capability report. It draws two frames with the identical sampled depth resource: case 0 clears depth to 1 and samples it to a red output; case 1 writes a triangle at depth zero and samples that result. The test performs real GPU fence waits and swapchain pixel readback before Present.

Release CTest: **D3D12 1/1 PASS; Vulkan 1/1 PASS** on NVIDIA GeForce RTX 4060 Laptop GPU. Hardware logs on both paths show `case 0 R=255` and `case 1 R=0`. These are actual observed sampled pixel values, not inferred from successful texture creation.

Added negative tests for multi-mip and storage D32 configurations. Debug test **compilation and both full native GPU regressions passed (2/2)**, D3D12 71.64 s and Vulkan 70.33 s. **Full Release `ALL_BUILD` also passed**, with existing nonfatal warnings. The all-suite CTest sweep was not rerun after this capability enhancement.

## Next gate

**Subsequent H3.6B-005** implemented a native dual-input HDR scene+D32 test shader on both APIs and measured real RGBA16F GPU pixels matching a CPU fog oracle. See [dual HDR+D32 GPU reference](BLACK_HORIZON_H3_6B_DUAL_HDR_DEPTH.md). The next missing gate is *per-pixel camera-ray reconstruction*, Scene weather uniforms, true sky classification and opt-in composition within Renderer::Render, with moving-camera captures and visual parity. Keep existing H3.6A weather unchanged until approved. No commit/push/reset/clean.
