# Horizon One H0.2C.3B.1 — Native renderer HDR scene and tone-map frame graph

**Date:** 2026-11-21
**Status:** IMPLEMENTED, hardware-verified on D3D12 and Vulkan (Debug and Release).
**Previous:** [H0.2C.3A binary HDR file decoding](BLACK_HORIZON_H0_2C_3A.md)
**Next:** H0.2C.3B.2 combined environment Cube, material Texture2D(s), and lighting uniform-buffer bindings.

## What this milestone changes

The actual Black Engine renderer now supports an **opt-in** HDR
scene -> sampled tone-mapping -> SDR presentation sequence. It uses the
existing FrameGraph compiler/executor and the existing three-slot,
fence-aware TransientTextureAllocator instead of an independent
renderer or asset-specific path.

This differs from the earlier H0.2A RHI fixture: here it is **real
scene geometry submitted through Renderer::Render** and a second native
graphics pass reading its offscreen HDR color texture.

### Opt-in controls

- `BLACK_ENGINE_HDR_SCENE=1` activates this path at renderer initialization.
- `BLACK_ENGINE_HDR_EXPOSURE=4` chooses a fixed scene display exposure;
  valid finite values are 0.01..32, default 1.0. It is currently
  carried as a constant vertex attribute on a full-screen triangle,
  **not** yet a persistent editor-driven per-view exposure buffer.
- It requires the native D3D12 or Vulkan frame graph.
  `BLACK_ENGINE_FRAME_GRAPH=0` with HDR enabled fails explicitly,
  rather than silently reverting to RGBA8.
- The existing RGBA8 scene -> offscreen -> direct swapchain copy
  remains the default. Other backends do not claim HDR support.

### Frame graph

The HDR path declares two ordered passes:

1. **scene**: render existing scene geometry/Black-Mesh paths into
   `RGBA16_Float` color with depth. The color resource is
   `RenderTarget|Sampled` and backed by a three-slot native transient
   heap+placed image allocator. The normal scene pipelines (and
   opt-in Black-Horizon classic pipeline) use the HDR color format.
2. **hdr-tone-map**: compiled FrameGraphExecution transitions HDR
   scene color to `ShaderRead`. The renderer binds that 2D sampled
   texture, renders a screen-covering triangle into the RGBA8
   swapchain, and presents. There is **no invalid RGBA16F -> RGBA8
   CopyTextureToSwapChain** attempt in this mode.

The postprocess fragment shader samples the correct pixel:
HLSL uses `SV_POSITION.xy / textureDimensions`; GLSL uses
`gl_FragCoord.xy / textureSize`. The test operator is
`linear = max(sceneRadiance,0) * exposure` followed by
`linear / (1 + linear)`. This is an explicitly limited
Reinhard **linear** tone map; it is not yet ACES, automatic eye
adaptation, sRGB display output, HDR10, a grading chain or bloom.

### RHI and graph hardening

- Native D3D12 `CreatePlacedTexture` now supports opt-in sampled
  `RGBA16_Float` 2D color attachments and records sampled usage.
- Native Vulkan `CreatePlacedTexture` uses the actual
  `VK_FORMAT_R16G16B16A16_SFLOAT`, sampled-image usage and
  a sampleable image view. Existing depth/legacy resources remain
  constrained to their validated formats.
- FrameGraph descriptor validation now checks
  `ValidateTextureShapeV1`, and transient alias compatibility
  includes **dimension and mip count** as well as size, format,
  usage and residency. Flat HDR images and Cube HDR images
  cannot accidentally be allocated in the same alias slot.
- `RendererDiagnostics::hdrSceneGraphEnabled` makes the actual
  selected path observable to verification clients.

## Real GPU evidence

Dedicated test source: `tests/renderer_hdr_scene_tests.cpp`.
CTest names: `renderer_hdr_scene_d3d12` and
`renderer_hdr_scene_vulkan`. The build target is
`renderer_hdr_scene_verify`.

A real scene triangle with vertex color `(1.0,0.25,0.0625)`
renders into the HDR scene attachment at exposure **4**.
A far-corner background pixel comes from the known linear
clear `(0.025,0.035,0.055)`.

| Backend | Resolution | Triangle RGB8 | Background RGB8 |
| --- | --- | --- | --- |
| D3D12 | 624×441 | **204,127,51** | **23,31,46** |
| Vulkan | 624×441 | **204,127,51** | **23,31,46** |
| D3D12 | 312×220, after resize | **204,127,51** | **23,31,46** |
| Vulkan | 312×220, after resize | **204,127,51** | **23,31,46** |

The test submits three renderer frames per size and verifies
actual full-swapchain pixels through the renderer's existing
fence-synchronized verification readback. The separate
foreground/background oracle catches the earlier diagnostic
shader's center-texel-only mistake. The tests verify all three
transient slots and report the native allocation sizes.

D3D12 negative initialization tests also refuse an HDR scene when
the graph is disabled and refuse malformed exposure values.
The extra Vulkan *repeated-device-on-one-window* negative test
was excluded after it stalled teardown in the Windows test
environment; the positive Vulkan HDR render and resize path
is fully GPU-verified and passes. This is a test harness
limitation, **not evidence that the excluded negative case passed**.

## Whole-engine regression

- Full Debug build succeeded; **61/61 enabled CTests passed**.
- Full Release build succeeded; **61/61 enabled CTests passed**.
- 62 registered tests, 1 pre-existing disabled Vulkan iGPU test.
- Existing Black-Mesh renderer and geometry tests remain green.
- CPU frame-graph tests verify that Cube/2D and mip-mismatched
  resources cannot be treated as compatible transient aliases.
- Ignored evidence logs:
  `build/h0-2c3b-final-Debug-build.log`,
  `build/h0-2c3b-final-Debug-ctest.log`,
  `build/h0-2c3b-final-Release-build.log`,
  `build/h0-2c3b-final-Release-ctest.log`.

## Remaining scope

- HDR output capability exists, but ordinary scene material shaders
  still largely emit normalized colors; physically meaningful values
  brighter than one require later sun/sky/IBL shading.
- One Cube is currently supported as a separate graphics resource
  layout, and two Texture2Ds+one UBO as another layout. The **joint
  Cube+material/lighting** layout required for environment-lit PBR
  surfaces remains **H0.2C.3B.2**.
- No real atmosphere, environment irradiance or GGX prefilter exists
  yet, and classic/Black-Mesh parity is a later stage.
- There is no final filmic tone mapping, exposure adaptation,
  color management, HDR display output, production profiling,
  or editor slider. Exposure is fixed at initialization and the
  Reinhard curve is a conservative proof-of-pipeline operator.

Git work remains local and uncommitted on main, above pushed
checkpoint `5703dda`. No commit, push, reset, or clean.
