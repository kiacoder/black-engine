# Black-Horizon BH-001 — Lighting Foundation

**Build note.** Generated header paths below describe the original build. See the [shader synchronization policy](SHADER_SYNC_POLICY.md) for current inputs and generated outputs.

**Prototype history.** The [November checkpoint](REPOSITORY_CHECKPOINT_2026-11-21.md) predates the [baked sky](../engine/black_horizon_baked_sky.h) and [local shadow](../engine/black_horizon_local_shadow.h) paths. Test counts and missing features below refer to individual milestones. See [current scope](CURRENT_STATUS.md#feature-scope).

**Status:** BH-001A/B and BH-001C.1–C.5 verified on D3D12/Vulkan; BH-001D.1 classic-mesh production Renderer preview implemented and tested, off by default. Black-Mesh atlas/streamed lighting, configurable light/material authoring, and HDR/IBL remain pending.
**Date:** 2026-11-20
**Scope:** new independent lighting model; no renderer integration yet.

## Implemented

- `engine/black_horizon.h/.cpp` provides a backend-neutral directional-light
  model, validated linear surface properties, simple ambient evaluation,
  and Lambert diffuse + GGX microfacet CPU reference evaluation.
- `tests/black_horizon_tests.cpp` validates parameter rejection,
  light direction, illuminance scaling, backface behavior, and metallic response.
- `engine/black_horizon_gpu.h` defines a fixed 64-byte, 16-byte aligned four-float4 GPU light record with normalization, transactional validation and zeroed reserved lanes. Dedicated tests verify the CPU packing contract in Debug and Release.
- `PipelineDesc::directionalLightingV1` opt-in adds a separate fragment-stage 64-byte slot: D3D12 root constants at b1/root index 1, Vulkan push constants at byte offset 64 (fragment stage). `IDevice::SetDirectionalLightingV1` binds that slot; unsupported backends return false.
- D3D12/Vulkan RHI tests now create an opt-in graphics pipeline. All 3 targeted Debug and Release suites pass (`black_horizon`, `rhi_d3d12`, `rhi_vulkan`). Binding invocation and pixel output are **not** yet directly tested.
- `engine/shaders/black_horizon_lit_sources.h` provides matching HLSL/GLSL fragment tests. Vulkan's first-party GLSL shader is compiled into `engine/shaders/generated/black_horizon_lit_frag.h` and registered in the exact-source SPIR-V lookup. The test shader uses a **fixed +Z normal**, basic directional Lambertian response and saturating RGBA8 output (not PBR).
- `tests/black_horizon_rhi_test.h` renders frontlit and backlit test triangles and verifies actual GPU pixels via readback. Focused `black_horizon`, `rhi_d3d12`, `rhi_vulkan` tests pass in Debug and Release on THINKCOCO after adding the Black-Horizon test link dependency.
- `black_horizon` is a separate CMake target. No Black-Mesh implementation
  buffers, streaming pages, or backend-specific native handles are referenced.

## Conventions

- `directionToLight` is **surface to source**, not the direction of emitted rays.
- Linear `color` multiplied by nonnegative `illuminanceLux` gives the light's
  RGB illuminance for this first model. Camera exposure and display transfer
  are explicitly not part of the reference evaluator.
- Unit normal and view vectors are normalized defensively in the evaluator;
  invalid zero/nonfinite vectors fail closed. For a production shader, inputs
  should be valid and normalization can be optimized later.
- `roughness` has a [0.045, 1] accepted range to avoid a singular BRDF.
- Ambient is a deliberately simple unshadowed test term, **not global illumination**.
- These are preliminary shader/reference semantics; visual calibration and
  physically rigorous unit handling are separate review gates.

## GPU RHI findings (verified in current source)

- The current raster pipeline uses a 24-byte position/color `MeshVertex`,
  one 64-byte WVP push-constant block, and a single RGBA8 render target.
- Surface normals/tangents/UVs exist as optional MeshData sidecars, but the
  production raster pipeline does not yet consume them as material inputs.
- The RHI now has a narrowly scoped optional graphics lighting-constant API,
  but still lacks a general per-frame uniform/descriptors interface.
- Frame Graph v0.3 currently schedules scene -> copy-to-swapchain, not a lighting
  accumulation pass or a sampled post-process.
- D3D12/Vulkan are the primary hardware implementation and verification targets.
  Older backends must retain their current path until lighting is explicitly supported.

## BH-001C.2 — world-space normal transformation foundation (2026-11-20)

- Added `engine/black_horizon_normal.h/.cpp` with a backend-independent,
  transactional local-to-world inverse-transpose normal transform that respects
  Black Engine's row-vector, row-major `Mat4` convention.
- The transform checks finite inputs, rejects singular and near-singular
  linear maps, ignores translation and normalizes the result.
- Added `tests/black_horizon_normal_tests.cpp` for identity, translation,
  rotation, nonuniform scaling, reflections, shear, invalid/zero vectors,
  singular transforms and tiny uniform scales.
- Dedicated `black_horizon` and `black_horizon_normal` suites pass in
  Debug (2/2) and Release (2/2).
- **Boundary at C.2:** this established CPU normal-space correctness only.
  C.3 subsequently added actual GPU normal attributes for identity transforms;
  per-object GPU normal-transform matrices remain future work.

## BH-001C.3 — real vertex normal stream to GPU (2026-11-20)

- `PipelineDesc::normalStreamV1` extends only opt-in graphics pipelines with
  a 12-byte per-vertex float3 normal stream at vertex binding/slot 2:
  HLSL semantic NORMAL0 / GLSL location 6. The legacy 24-byte
  `MeshVertex` and instance stream at slot 1 remain intact.
- `IDevice::BindNormalBuffer` checks stride and opt-in pipeline support;
  D3D12 binds IA vertex slot 2 and Vulkan binds input binding 2.
- New HLSL and GLSL vertex+fragment test shaders consume interpolated
  normals. Vulkan source is compiled into generated SPIR-V and registered
  by exact source match like the existing canonical shaders.
- `tests/black_horizon_rhi_test.h` now holds an additional pixel-readback
  oracle that switches vertex normals (+Z/-Z) while leaving light direction
  (+Z) fixed, proving brightness depends on real GPU mesh-normal input.
- Focused `black_horizon`, `black_horizon_normal`, `rhi_d3d12`, and
  `rhi_vulkan` tests pass Debug (4/4) and Release (4/4).
- Full Black Engine Debug and Release builds pass. Both complete CTest runs:
  **54 registered / 53 enabled passing / 0 failed / 1 intentionally disabled**
  (`rhi_vulkan_igpu`). Logs: `build/bh001c3-full-{debug,release}-ctest.log`.
- **Boundary:** the current test uses identity object transforms and a
  diffuse-only fragment shader; the CPU inverse-transpose normal transform
  is not yet wired to the GPU normal stream. A full scene renderer lit path,
  GGX materials, and Black-Mesh virtual page shading are not implemented.

## BH-001C.4 — GPU inverse-transpose normal matrix (2026-11-20)

- Added `GpuNormalMatrixV1` (48 bytes, three 16-byte rows) and
  `PackNormalMatrixV1`: validated inverse-transpose normal matrix under
  row-vector conventions; rejects degenerate/nonfinite input transactionally.
- `PipelineDesc::normalMatrixV1` adds an opt-in vertex-stage normal-matrix
  constant interface. D3D12 uses b2/root index 2 (12 DWORDs), alongside
  existing WVP b0 and fragment lighting b1. Vulkan uses vertex-stage
  push constants at bytes 128..175, plus existing WVP 0..63 and
  fragment lighting 64..127; **Vulkan devices reporting fewer than 176 bytes
  of push-constant capacity refuse this pipeline**.
- New `black_horizon_matrix_sources.h` contains HLSL and GLSL vertex
  shaders transforming the separate normal stream by the normal matrix.
  The GLSL variant is compiled to generated first-party SPIR-V and recognized
  by the Vulkan RHI's exact-source shader registry.
- Shared D3D12/Vulkan test suite verifies front/reverse normal matrix and
  also non-uniform scale and rotation by **actual rendered swap-chain pixels**,
  not merely compiling or dispatching shaders.
- Full Debug and Release builds and CTest suites pass: **54 registered, 53
  enabled passing, zero failures, one intentionally disabled Vulkan iGPU test**
  in each configuration. Verification logs are under `build/bh001c4-full-*`.
- This opt-in interface does not alter existing unlit/legacy pipelines.
- Production renderer integration, normal-matrix lifetime for instances and
  Black-Mesh pages, GPU GGX and material parameters, and HDR/tone mapping
  are **not yet implemented**.

## BH-001C.5 — opt-in GPU GGX materials (2026-11-20)

- Added `GpuMaterialV1`, a 32-byte, 16-byte-aligned block with linear
  RGB base color, metallicity, roughness and normalized view direction.
  `PackMaterialV1` validates input and rejects invalid data transactionally.
- `PipelineDesc::materialV1` and `IDevice::SetMaterialV1` add an opt-in
  fragment material binding; unsupported legacy backends return false.
  D3D12 uses b3/root index 3 (8 constants). Vulkan uses fragment
  push constants at bytes 176..207, requires at least 208 supported bytes,
  and refuses devices with insufficient push-constant capacity.
- Shader sources in `engine/shaders/black_horizon_material_sources.h`
  implement Cook-Torrance GGX normal distribution, Smith-Schlick
  geometry, Schlick Fresnel, energy-balanced Lambert diffuse and
  metallic F0. Vulkan GLSL is compiled to generated SPIR-V and registered
  by canonical exact-source matching. Shading uses actual mesh normals
  transformed by BH-001C.4's GPU normal matrix.
- The dedicated native RHI readback helper compares **five material
  combinations** to the CPU `EvaluateDirect()` reference within
  7/255 channel tolerance; it also rejects materially invariant GPU
  output. The test uses an identity normal transform and directional
  lighting at carefully chosen low lux to avoid RGBA8 clipping.
- Full Debug and Release builds pass, with **53/53 enabled tests passing**
  in each configuration (54 registered, one pre-existing Vulkan iGPU test
  disabled). Logs: `build/bh001c5-full-{Debug,Release}-{build,ctest}.log`.
- **Scope boundary:** first GGX shader is direct-light-only with a
  constant per-draw view vector; no per-pixel camera-position view,
  normal maps, textures, IBL, HDR accumulation or production
  renderer integration yet. Ambient/test environment is not part
  of the parity comparison, and color is clamped for RGBA8 readback.

## BH-001D.1 — opt-in classic mesh renderer integration (2026-11-20)

- Preview activation: `BLACK_ENGINE_BLACK_HORIZON=1`. Default/unset keeps
  the existing unlit path and existing Black-Mesh behavior unchanged.
- At renderer initialization on D3D12/Vulkan, create a separate native
  opt-in pipeline from the proven BH-001C.4 inverse-transpose vertex shader
  and BH-001C.5 GGX fragment shader. Other backends reject the explicit
  preview instead of silently pretending to support it.
- `MeshGpu` now owns an optional GPU normal-sidecar buffer created only
  for authored `MeshData::normals` when the preview is active. Reconciliation,
  LOD replacements, rollback and GPU-driven cleanup retire normals with
  corresponding vertex/index resources.
- Classic direct draws bind the lit pipeline, per-object inverse-transpose
  normal matrix, directional light, GGX material constants and authored
  normal stream. Missing normals or singular transforms fall back to the
  established unlit pipeline; no legacy `MeshVertex` ABI changes.
- Preview disables GPU-driven classic culling and auto-instancing while
  active, explicitly prioritizing correctness over performance. Black-Mesh
  atlas / out-of-core streamed draws remain **unlit**, not yet integrated.
- Preview parameters are currently **fixed**: directional light
  `{0.3,0.4,0.85}` at 3 lux, simple default material baseColor
  `{0.8,0.8,0.8}`, metallic 0, roughness 0.5, constant view
  direction `{0,0,1}`. They are **not yet** scene/editor light or
  material components; HDR, camera vectors and textures remain pending.
- `RendererDiagnostics` exposes `blackHorizonClassicEnabled` and
  `blackHorizonLitDrawCalls` to distinguish actual lit submissions.
- `tests/renderer_black_horizon_tests.cpp` provides end-to-end GPU pixel
  readback through the actual `Renderer` for D3D12 and Vulkan with three
  distinct live Scene objects: front normals bright, reversed normals
  dark, and missing normal streams falling back unlit. The two new
  CTest entries run only with explicit preview environment variables.
- Initial test harness accidentally reused the same Scene stack address
  and scene revision, causing the renderer to reuse the cached scene.
  This harness error was corrected by keeping separate Scene instances
  alive. A more robust Scene lifetime identity for cache invalidation
  remains an independent engine improvement.
- The full Debug and Release builds and CTest suites passed **55/55 enabled
  tests each** (56 registered, one intentionally disabled Vulkan iGPU).
  Following an explicit legacy-backend guard change, the four focused
  renderer native tests passed in Debug and Release again. Logs under
  `build/bh001d-full-*` and `build/bh001d-final-*`.
- **Limitation:** This is a classic-draw preview, not Black-Horizon lighting
  across the whole renderer, Black-Mesh cluster pipeline, or a user-authored
  lighting/material system.

## BH-001D.1 visual-preview correction (2026-11-20)

- User screenshot showed grayscale objects, black shadow-facing surfaces, and
  plastic-looking highlights. Root causes identified in the original preview:
  the GGX material shader ignored mesh vertex colors, returned pure black
  for unlit-facing normals, used no ambient component, and sent linear
  radiance directly into RGBA8 without display tone mapping.
- Added separate `black_horizon_preview_sources.h` HLSL/GLSL fragment shader,
  with material-base-color × vertex-color, ambient fill, GGX direct light,
  Reinhard tone mapping, and approximate gamma-to-display. The CPU-parity
  `black_horizon_material_sources.h` GGX reference remains unchanged.
  Compiled and registered matching Vulkan preview SPIR-V.
- Classic preview light changed to upward/front directional lighting, 3.6 lux,
  blue-tinted ambient fill `{0.32,0.37,0.47}`, default material baseColor
  `{1,1,1}`, roughness 0.78, metallic 0.
- The demo preview geometry now duplicates vertices per triangle and generates
  correctly outward-facing flat face normals. The original unlit demo geometry
  is unchanged when the flag is off.
- Added GPU readback assertion that authored red vertex color is retained.
  Production renderer lighting tests and RHI tests pass on D3D12 and Vulkan.
- Full builds and CTest regression pass in Debug and Release, **55/55 enabled
  tests per config**, 56 registered, one pre-existing disabled iGPU test.
  Logs: `build/bh001d-visual-full-*`.
- Still not a final renderer: no scene-configurable lights/materials,
  HDR/IBL/shadows, per-pixel camera view direction, or Black-Mesh page shading.
  **0 FPS** in initial screenshot requires separate diagnosis if it persists
  after the app has run beyond the initial title sample window.

## BH-001D.2 — separate studio lighting showcase (2026-11-20)

- Added `apps/engine/black_horizon_showcase.h`, a separate, deterministic
  14-object studio scene: neutral floor and backdrop, five pedestal spheres
  with distinct color/metallic/roughness combinations, and two reference boxes.
  Smooth sphere normals and flat box normals are authored explicitly; triangle
  winding is outward and checked by an automated regression test.
- Select with `BLACK_ENGINE_DEMO=horizon` plus
  `BLACK_ENGINE_BLACK_HORIZON=1` before launching `black_engine.exe`.
  If the lighting flag is missing, the showcase fails explicitly; unset
  `BLACK_ENGINE_DEMO` to restore the original 63-object geometry stress demo.
- `MeshData` now has validated, backward-compatible `pbrMetallic` and
  `pbrRoughness` per-mesh default values for opt-in classic GGX shading.
  The 24-byte vertex ABI remains unchanged. This is not yet a per-triangle
  material table or an editor-integrated material system.
- The studio camera starts at (0,2.5,10.5) angled down, with a larger viewing
  distance than the original stress demo. The idle window title now reads
  `idle (on-demand)` rather than misleading `0 fps`: engine frames are
  submitted on changes instead of continuously while the scene is static.
- Added `tests/renderer_black_horizon_showcase_tests.cpp` with D3D12 and
  Vulkan renderer pixel-readback tests. These validate scene setup, authored
  normals, material variation, triangle winding, 14 actual lit draw calls,
  and visibly colored swapchain pixels.
- Studio preview shader has a limited ambient specular approximation so
  metallic swatches remain visible without a proper environment probe.
- Full Debug and Release regression runs: **58 registered, 57 enabled pass,
  one pre-existing Vulkan iGPU disabled**. After the final triangle-winding
  correction, the two showcase plus two classic BH renderer tests passed in
  Debug and Release again (4/4 each). Logs are in
  `build/bh-showcase-full-*` and `build/bh-showcase-final-*`.
- Future work: per-pixel world-space camera vectors, environment lighting,
  actual shadows, HDR/tone mapping, authorable scene light components,
  real metallic reflection probes, and Black-Mesh streaming shading.

## BH-001D.2 follow-up — visual review after user screenshot (2026-11-21)

- User reported that the first five-sphere studio image looked poor. The
  screenshot and source review confirmed the dominant blank wall, chunky
  stands, oversize floor slab, flat lighting and weak metallic reflection
  cues; synthetic highlights alone cannot replace a real environment.
- Reworked the opt-in showcase into a tighter 50-degree-field-of-view
  five-swatch row, with a narrower low stage, reduced pedestals and
  no giant gray wall. Camera starts closer and matches renderer test framing.
- The preview HLSL/GLSL shading now includes **analytic reflection-card
  lobes**, using the normal-reflection vector and material roughness,
  plus filmic ACES-like tone mapping. These are a temporary visualization
  aid; they are NOT captured environment probes, HDR image-based lighting
  or real light-source geometry. The independently CPU-verified GGX shader
  remains untouched. Vulkan's generated SPIR-V was updated.
- Added an opt-in BMP capture path to the showcase GPU test
  (`BH_SHOWCASE_CAPTURE=1`), using 1280x720-ish hidden window sizing.
  Captured actual D3D12 GPU readback and visually inspected it. It remains
  a simple shader diagnostic image; it is not production-quality lighting.
- D3D12 and Vulkan showcase/classic focused tests pass 4/4 in Debug and
  Release; complete CTest suites also pass **57/57 enabled** in Debug and
  Release (58 registered, one intentionally disabled Vulkan iGPU).
- The new Debug `build/Debug/black_engine.exe` was built. The Release
  `black_engine.exe` rebuild could not overwrite the running, locked
  user process (LNK1104); the Release RHI/renderer libraries and test
  executables were built successfully. Close the user window before
  rebuilding the Release app executable.
- Acceptance gap remains large: **directional shadows, ambient occlusion,
  actual reflection probes/IBL, HDR render targets, camera-correct
  per-pixel view vectors and proper scene lighting controls**. Prioritize
  engineering those features rather than making another superficial
  showcase mockup. Maintain strict opt-in backward compatibility and
  leave Black-Mesh's virtualized runtime unchanged.

## Remaining BH-001C / BH-001D production integration gates

1. Add a per-object GPU normal-transform contract (inverse-transpose),
   and verify rotation, nonuniform scaling, and negative scale in pixel tests.
2. Decide normals source for both conventional static mesh and streamed
   Black-Mesh pages. Preserve existing position/color vertex ABI where possible.
3. Extend the hardware-proven normal-stream HLSL/GLSL shader path to GGX
   material parameters and compare GPU output against CPU reference tests.
4. Extend the verified opt-in classic renderer preview to authorable scene
   light/material properties, camera-correct view vectors, and Black-Mesh
   atlas/streaming submissions without regressing the default unlit path.
5. Only after the lit raster path is verified, evaluate HDR render target,
   exposure, and sampled tone-mapping as distinct frame-graph extensions.

## Acceptance criteria

- Debug/Release dedicated Black-Horizon tests pass.
- BH-001C proves fragment lighting constants reach the GPU and change rendered
  triangle pixels in both native backends; it **does not** yet provide production
  object lighting, real normal/material input, a lit renderer mode or full GI.
- Future production-lighting acceptance must render matching reference scenes on both D3D12 and Vulkan,
  verify light rotation/roughness/metallicity and report native GPU timing.
- No commits, pushes, destructive cleanup or publishing without approval.
