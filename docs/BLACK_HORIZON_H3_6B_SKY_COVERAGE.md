# Black-Horizon H3.6B-007 — Explicit opaque/sky coverage for HDR fog

**2026-11-24 | Experimental native D3D12 + Vulkan only | local/uncommitted.**

## Problem resolved for opaque pixels

A device depth of 1 can represent the untouched sky, but the far plane and depth precision can also make opaque geometry have depth at or very near 1. Earlier H3.6B-006 shader guessed `z>=1-epsilon` meant sky. That heuristic was wrong for near-far opaque surfaces.

H3.6B-007 uses the already-present HDR Scene **alpha channel as an explicit opaque-coverage marker**, rather than another transient texture:

- In the experimental `BLACK_ENGINE_H36B_FOG=1` path, the Scene's HDR target is cleared with alpha=0, indicating no opaque geometry coverage.
- The Black-Horizon atmosphere *background* renderer uses an opt-in RGB-only color attachment write mask. Its visible sky RGB remains unchanged while it preserves the alpha=0 marker.
- Opaque geometry pipelines retain the normal RGBA mask; their alpha=1 output marks actual surface coverage, independent of depth.
- The HDR weather shader fetches scene color and sampled D32 depth from the **same pixel**; sky is detected by `sceneHdr.a<0.5`. It then uses an explicit sky integration horizon, or the reconstructed perspective world ray distance to an opaque surface.
- Tonemapping still samples the separate fogged HDR target. The legacy/default HDR renderer clears alpha=1 and uses normal RGBA writes, with no new fog pass unless opted in.

## Backend contract

`rhi::PipelineDesc::colorWriteMaskV1` has a safe default `0xF` (RGBA). D3D12/Vulkan accept only `0xF` and `0x7` (RGB, preserves alpha). D3D12 maps to `D3D12_RENDER_TARGET_BLEND_DESC::RenderTargetWriteMask`; Vulkan maps to `VkPipelineColorBlendAttachmentState::colorWriteMask`. Unsupported reduced/browser backends explicitly reject nondefault masks rather than claiming functionality without implementing it.

The canonical H3.6B per-pixel HLSL/GLSL shader now reads scene HDR alpha instead of inferring sky from forward Z; the generated GLSL, SPIR-V and C++ embedded array were regenerated together and passed the source-sync check. No changes were made to the existing atmosphere background shader sources or their canonical SPIR-V artifacts.

## Actual RTX 4060 hardware proof, Release

The isolated `black_horizon_weather_per_pixel_gpu_test.h` now checks **nine RGBA16F readback samples**, covering three off-center ray positions across:

1. No geometry, depth=1, coverage=0 (sky)
2. Near opaque triangle, depth=0, coverage=1
3. **Synthetic opaque far-plane coverage**, depth=1, coverage=1

Case 1 and case 3 have different depth, but cases 0 and 3 have **exactly the same depth value** and differ only in coverage. At the center probe (x=312):

| Condition | GPU HDR red | CPU oracle red |
|---|---:|---:|
| Sky (z=1, alpha=0) | 0.4087 | 0.4087 |
| Near opaque (z=0, alpha=1) | 3.4609 | 3.4618 |
| Synthetic far opaque (z=1, alpha=1) | 0.9912 | 0.9913 |

This far-plane condition is **synthetic coverage** (an intentionally forged HDR alpha input with depth=1), not a claim that a far-plane triangle survived depth-LESS clipping. It proves the weather shader respects the coverage contract rather than just guessing from depth.

**Both native full RHI Release CTests PASSED** with the expanded oracle; Vulkan runtime ~93.02s, D3D12 runtime ~97.05s. These are notably slower than prior runs and need profiling if persistent; they are not production frame times.

**Both native experimental live-renderer Release tests PASSED** after adding a physical-atmosphere scene to actually exercise the RGB-only background pipeline, including camera movement, resize, Scene weather revision, four-frame input lifetime and CPU sky+fog comparison. Both returned identical real tone-mapped center sky RGB **(88,113,140)** in the daytime atmosphere test. Baseline-inclusive Release subset (original HDR D3D12/Vulkan, new live D3D12/Vulkan, shader sync) passed **5/5**. A full CTest registry sweep was not run.

## Limitations / remaining gates

- The HDR alpha is a valid **opaque coverage** convention, not a general visibility/object-ID buffer. Transparent and blended materials need a separate explicit coverage/transmittance model and should not be treated as fully opaque.
- Scene HDR alpha is reserved for coverage **only when the new fog path is opted in**; this does not establish a general renderer-wide alpha convention for all pipelines.
- Opaque geometry output alpha must be 1 for the coverage rule. Shader/material families with non-opaque alpha outputs require audit and/or a dedicated mask target before production signoff.
- This still implements homogeneous constant-source fog; layered fog, height gradients, 3D cloud density/lighting, physical sky-surface energy exchange and accepted full-scene visual capture have not been implemented.
- Native RHI monolithic teardown access violations observed in earlier sessions are not proven fixed by passing these runs. The 90+ second runtimes also warrant profiling.

**Next:** add a documented translucent-material coverage policy, implement validated GPU height-dependent fog to match the CPU analytic integral, add moving-camera visual captures and cross-API image quality checks. Maintain default renderer and `run-black-horizon.cmd` unchanged.

No commit, push, reset, clean, or unrelated process termination.

## Final QA closeout (2026-11-24)

A fresh full Release `ALL_BUILD` completed **exit 0** after the reduced/backend fail-closed guard additions. A reduced-backend and shader/graph Release suite passed **6/6**: `rhi_d3d11`, `rhi_d3d9`, `rhi_opengl`, `rhi_capabilities`, `black_horizon_weather_per_pixel_shader_sync`, and `black_horizon_weather_graph`. Existing D3D12/Vulkan original HDR + new live Renderer suite previously passed **5/5**; expanded full native D3D12/Vulkan RHI tests also independently passed. `git diff --check` returned exit 0 (existing LF-to-CRLF informational warnings). Current CTest registry **88**, NOT a full 88-test sweep. All source and docs remain local/uncommitted.
