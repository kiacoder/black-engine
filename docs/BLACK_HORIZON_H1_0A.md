# Horizon One H1.0A — Textured GGX Direct Material Shader

**Build note.** Generated header paths below describe the original build. See the [shader synchronization policy](SHADER_SYNC_POLICY.md) for current inputs and generated outputs.

**Date:** 2026-11-21
**Status:** IMPLEMENTED, verified on native D3D12 and Vulkan; full Debug and Release regressions green.
**Previous:** [H0.2C.3B.2 combined HDR Cube/material/light descriptors](BLACK_HORIZON_H0_2C_3B_2.md)
**Next:** H1.0B — real mesh UV stream, separate linear/sRGB texture semantics, material assets and actual renderer scene-material integration. Later H1.1+ — physically based diffuse irradiance and roughness-prefiltered specular IBL.

## What actually shipped

A new **textured Cook–Torrance GGX direct-lighting fragment shader** consumes
all three verified H0.2C.3B.2 fragment bindings in one draw:

- t3/s3 (Vulkan set=0 binding=3): sampled RGBA8 material albedo Texture2D.
- b5 (Vulkan set=0 binding=5): real 256-byte HostVisible fragment uniform.
- t7/s7 (Vulkan set=0 binding=7): sampled RGBA16F HDR environment TextureCube.

The shader receives **interpolated world-space normals** from the existing
BH-001C.4 inverse-transpose normal-matrix vertex shader, together with
light direction/intensity, light color, view direction, metallic and
perceptual roughness. Its BRDF is the same previously verified
`EvaluateDirect` model: Schlick Fresnel, GGX normal distribution,
Schlick–Smith geometric attenuation and Fresnel-weighted Lambert diffuse.
Metallic materials have zero diffuse lobe. It outputs linear HDR
radiance, never `saturate`/clamp to SDR in the material shader.

The previously implemented **HDR scene color / sampled fullscreen tone map**
is reused to display the result. Test tone mapping is linear Reinhard
`hdr/(1+hdr)`, with fixed exposure 1. No production filmic/grading
claim is made.

### Code files

- `engine/black_horizon_textured_pbr.h/.cpp`: a versioned, exactly
  **256-byte**, alignas(16) std140/HLSL cbuffer-compatible parameter
  ABI, fail-closed validation/packing, and a CPU reference built on
  the existing `EvaluateDirect` evaluator.
- `engine/shaders/black_horizon_textured_pbr_sources.h`: byte-identical
  logical-resource HLSL and GLSL shaders.
- `engine/shaders/black_horizon_textured_pbr.frag` and
  `engine/shaders/generated/black_horizon_textured_pbr_frag.h`:
  offline compiled GLSL and generated Vulkan SPIR-V blob.
- `engine/rhi/rhi_vulkan.cpp`: registers the exact GLSL source with
  the generated SPIR-V shader selection path.
- `tests/black_horizon_textured_pbr_tests.cpp`: CPU validation and
  direct-GGX oracle tests.
- `tests/black_horizon_textured_pbr_rhi_test.h`: native HDR scene
  fragment -> independent sampled tone-map pass -> swapchain GPU
  readback; called by both `rhi_d3d12` and `rhi_vulkan`.
- `CMakeLists.txt`: adds the reusable module to `black_horizon` and
  registers the dedicated `black_horizon_textured_pbr` CPU CTest.

### Material/light ABI

Five populated `float4` blocks (followed by reserved padding to 256 bytes):

| Float4 | Semantics |
| --- | --- |
| baseFactorMetallic | linear base RGB multiplier; metallic w |
| roughnessEnvScale | perceptual roughness x; diagnostic environment weight y |
| directionIntensity | normalized surface-to-light XYZ; illuminance w |
| lightRgb | linear light RGB |
| viewDirection | normalized surface-to-viewer XYZ |

The CPU packer checks all finite inputs, [0,1] material factors and metal,
roughness [0.045,1], environment weight [0,16], and valid nonzero
normalizable view/light directions. Invalid material/light/view values
leave the output unchanged. The 256-byte UBO uses the already verified
per-draw immutable D3D12/Vulkan descriptors.

## Important environment-lighting boundary

The shader **does not pretend the raw Cube is an irradiance map or a
GGX-prefiltered specular reflection map**. Its optional diagnostic
environment term samples Cube radiance in the world-normal direction
and adds `radiance * weight * albedo * (1-metallic)` solely to prove
the end-to-end HDR image/material binding. Its default weight is **0**.

Physically based image-based lighting still needs diffuse irradiance
integration, GGX roughness-dependent prefiltered Cube mips, a BRDF
lookup/integration step, and proper multiple-scattering energy handling.
The direct directional-light BRDF does not depend on the diagnostic
environment term.

## GPU test evidence (2026-11-21)

Seven separate real native-GPU draws use a **sampled RGBA8 material
albedo texture**, sampleable HDR Cube, descriptor-backed material UBO
and true interpolated normal stream. The output goes to a separate
`RGBA16_Float` scene target, then into an RGBA8 swapchain through
the verified per-pixel HDR tone-map pass. Each GPU pixel is compared
to the independent CPU reference `EvaluateTexturedPbrV1` (which calls
the previously verified `EvaluateDirect`) within 7 RGB8 counts.

| Case | Meaning | D3D12 RGB8 | Vulkan RGB8 |
| --- | --- | --- | --- |
| 0 | dielectric, roughness 0.5 | (171,111,104) | (171,111,104) |
| 1 | fully metallic, roughness 0.5 | (206,142,134) | (206,142,134) |
| 2 | aligned light, smooth roughness 0.18 | (247,246,245) | (247,246,245) |
| 3 | aligned light, roughness 0.85 | (167,96,89) | (167,96,89) |
| 4 | off-axis view, partial metal | (126,67,61) | (126,67,61) |
| 5 | diagnostic Cube term enabled | (193,129,119) | (193,129,119) |
| 6 | higher direct light intensity | (223,186,180) | (223,186,180) |

The test refuses to pass if changing metallic, roughness, viewing
direction, lighting intensity or environment diagnostic does not
actually move the GPU pixels. The smooth/rough test uses an aligned
light because an off-specular view would make roughness changes
effectively invisible after RGB8 quantization.

D3D12 and Vulkan pixels matched **byte-for-byte** across all seven
cases. The existing CPU normal-matrix and direct BRDF tests continue
to pass.

### Full project regression

- Debug full-engine build: PASS; **62/62 enabled CTests passed**.
- Release full-engine build: PASS; **62/62 enabled CTests passed**.
- **63 registered**, one pre-existing intentionally disabled
  `rhi_vulkan_igpu` test.
- Other Black-Mesh, renderer, RHI and HDR tests remain green.
- Ignored evidence logs:
  `build/h1-0a-full-Debug-build.log`,
  `build/h1-0a-full-Debug-ctest.log`,
  `build/h1-0a-full-Release-build.log`,
  `build/h1-0a-full-Release-ctest.log`.

## Explicit unimplemented scope

1. The test samples the 2D texture at fixed UV=(0.5,0.5).
   **No general UV mesh stream / per-pixel UV material mapping yet.**
   Geometry color data is not repurposed as a production UV ABI.
2. Sampled `RGBA8_Unorm` albedo values are interpreted as
   **linear** for this test, because the RHI has no authored sRGB
   Texture2D format/view contract yet. A glTF base-color texture is
   **normally sRGB-encoded** and must be converted correctly before
   applying PBR mathematics. Do not call this glTF-ready.
3. No scene `MaterialAsset`/`MaterialInstance` or per-object
   material assignment/editor property is wired to this shader yet.
   Existing opt-in HDR scene pipeline remains separate.
4. No material UVs, tangent-space normal mapping, occlusion,
   packed metallic-roughness maps, emissive, alpha mask/blend, physically
   filtered IBL, procedural sky or shadowing.
5. No full Black-Mesh virtualized-geometry material parity yet.
   Keep geometry/residency systems independently versioned.
6. Shader uses the existing one-directional-light BRDF and legacy
   normal-stream/normal-matrix vertex path. Uniform data is versioned
   for later extension; no new Vulkan push constants are introduced.

## Technical research anchors

- Khronos glTF 2.0 material color encoding, ORM packing, metallic roughness:
  https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html
- Google's Filament PBR guide (GGX, Fresnel, energy balance):
  https://google.github.io/filament/main/materials.html
- Vulkan tutorial: PBR lighting and metallic-roughness BRDF:
  https://docs.vulkan.org/tutorial/latest/Building_a_Simple_Engine/Lighting_Materials/04_lighting_implementation.html

**Git:** local, uncommitted changes on `main` above the last pushed
checkpoint `5703dda`; no commit/push/reset/clean.
