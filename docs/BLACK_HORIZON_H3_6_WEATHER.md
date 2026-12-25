# Black-Horizon H3.6A — Exponential Height Fog & procedural volumetric clouds

## Current playable sky versus H3.6 weather (2026-12-20)

The approved cumulus backdrop is a separate baked render path. Its animated atlas lookup is not evidence that H3.6 live provider lighting, clouds or fog shipped. The technical notes below concern their original experiments.

[Project Horizon cumulus guide](PROJECT_HORIZON_CUMULUS_SKY.md)

**Latest status 2026-11-23:** **Technically tested H3.6A.1 prototype, NOT visually accepted.** The user rejected the cloud silhouettes and fog rendering, then explicitly selected research/architecture mode. Further arbitrary shader-noise tuning is not the next approved design task. [Modular fog/cloud ADR](BLACK_HORIZON_MODULAR_WEATHER_ARCHITECTURE.md) is **design only**, not an implemented runtime provider registry. See [CURRENT_STATUS](CURRENT_STATUS.md) for qualified latest QA and the intermittent iGPU teardown issue.

## Why this replaces the terrain experiment

The user rejected the procedural landscape introduced for the lower-hemisphere
blackness. That terrain implementation and its separate CTest were fully
removed. It has **not** been retained as a default or hidden geometry.
Black-Horizon still displays the original five-sphere test stage and its
underlying physical H3 atmosphere.

Unreal Engine separately provides:
- **Exponential Height Fog**: density decreases exponentially with altitude,
  includes fog density, height falloff, start distance, directional in-scatter,
  and an optional second fog layer; see Epic's
  [Exponential Height Fog documentation](https://dev.epicgames.com/documentation/en-us/unreal-engine/exponential-height-fog-in-unreal-engine).
- **Volumetric Clouds**: an authored, 3D volume texture/material whose density
  is ray-marched, optionally using Beer cloud shadow maps or secondary
  volumetric shadow rays; see Epic's
  [Volumetric Clouds documentation](https://dev.epicgames.com/documentation/en-us/unreal-engine/volumetric-cloud-component-in-unreal-engine).

Our **H3.6A is deliberately narrower**: a physically motivated procedural
sky-background preview with real exponential altitude density and an opt-in
six-sample cloud density ray march. It is not a claim of Unreal or Lumen
feature parity.

## Renderer design

- Backend-neutral contracts in `engine/black_horizon_weather.h`:
  `ExponentialHeightFogV1`, `VolumetricCloudLayerV1`, validation, and
  `EvaluateExponentialHeightFogV1` (64-sample CPU optical-depth reference).
  Density is `rho(h)=rho0*exp(-heightFalloff*max(h-referenceHeight,0))`.
  Fog transmittance is `T=exp(-integral(rho ds))`. The CPU test rejects
  invalid/non-finite input transactionally and checks altitude/distance.
- `engine/renderer.cpp` uses spare fields `GpuAtmosphereV1.reserved[1..3]`
  for fog density, fog height falloff and cloud coverage. Original
  `reserved[0]` remains camera altitude. No uniform ABI/FrameGraph resource
  layout change. Existing Sun/sky LUT shader math ignores these spare fields,
  so live fog/cloud toggles do not rebuild physical sky LUTs. Packed UBO
  contents are compared within the existing fence-safe three-slot ring to
  avoid stale settings when a toggle changes.
- `black_horizon_atmosphere_background_sources.h` adds an HDR
  full-screen sky-background fog and cloud path in **both HLSL and GLSL**.
  Fog integrates a *fixed 18-km virtual background ray* using 12 height
  density midpoint samples; its in-scatter RGB is derived from the actual
  Sky-View LUT near the horizon, with slight warm atmospheric scale. The
  virtual ray is an intentional fallback where there is **no visible ground
  or physical geometry**; it is not a physically correct point on a planet.
  Clouds now march 6 depth samples through a fixed layer from **1.7–3.9 km**,
  evaluate two octaves of smooth 3D procedural density noise,
  use Beer–Lambert extinction and a bounded day/Sun-view source term, and
  fade toward the horizon where the low sample count aliases.
  Cloud integration is done before near-camera exponential fog blending;
  the physical sky and solar disk remain the source behind both effects.
- Vulkan's compiled SPIR-V source must agree with the canonical GLSL.
  `tools/compile_atmosphere_background_shader.py --write` regenerates
  `engine/shaders/black_horizon_atmosphere_background.frag`,
  `.frag.spv`, and the generated SPIR-V uint header.
  `--check` verifies that all three are synchronized and SPIR-V validates.
- The **original no-weather output** remains opt-in preserved if both
  environment flags are disabled, and no ground mesh is present.
- The interactive app receives **F** and **C** runtime toggle controls, with
  redraw and fence-safe update without physically regenerating the sky LUT.

## Run the demo

Close older Black Engine processes and run:

```powershell
# Run these commands from your Black Engine repository root.
.\run-black-horizon.cmd                     # Physical sky + fog + clouds
.\run-black-horizon.cmd nofog               # Clouds only, black ground below
.\run-black-horizon.cmd noclouds            # Fog only
.\run-black-horizon.cmd nofog noclouds      # Original bare physical sky
.\run-black-horizon.cmd vulkan              # Vulkan backend
```

Fly with WASD, Space/Ctrl, right-mouse/T look, Esc release.
Press **F** to turn fog on/off, **C** to turn clouds on/off in the *same* scene.
The older `aerial` parameter remains a separate H3.5B local classic-material
experiment; it is not the same as the new exponential sky-fog preview.

## Real hardware verification

Permanent CTest: `renderer_horizon_weather_fog_clouds` calls
`tools/black_horizon_weather_verify.py`.
It runs **four static modes per API**, plus a **four-frame in-place toggle
sequence per API**, on the *actual D3D12 and Vulkan HDR renderer*.

The first accepted Release 624×441 experiment reports:
- No fog: **60.3386%** near-black pixels in the lower 45% of the frame.
- Height fog enabled: **0%** near-black pixels in that region, with **no
  extra terrain geometry**, normal sky source and stage preserved.
- Cloud-only: upper 30% changes with average RGB MAE **15.69** against clear
  sky; lower-half remains the original black (fog independent).
- Fog+clouds versus fog-only: upper 30% changes MAE **4.04**.
- Reference center-sphere pixel unchanged: max channel difference **0**.
- D3D12 and Vulkan raw captures agree with sub-0.02 mean RGB-channel
  difference in each weather configuration (no automatic flipping).
- In-place toggling reproduces the four separate modes on both APIs.
  Transmittance/multiple-scattering/sky-view LUT build counters remain at
  **one** throughout the four-frame toggles.
- SPIR-V source sync check passes, and the test stores image differences,
  metrics and JSON under `build/black_horizon_weather_<CONFIG>/`.
- This is a *targeted* first-slice acceptance. Full registry acceptance is
  separately tracked in `Desktop/work.md`.

## Known limitations / production roadmap

1. The current exponential fog is on **HDR sky background only**. It can
   replace the visible black void, but it does **not yet** apply to sphere,
   landscape, glTF/PBR materials or arbitrary scene depth. A production
   scene-depth-aware HDR fog pass must account for actual world positions,
   clipping, and in-scattering in front of every surface.
2. The bounded 24-km ray assumes an unseen **virtual background**. It
   replaces visually empty space with a lit participating medium; it does
   not synthesize ground, oceans, a planet surface or plausible underground
   visibility. For realistic landscapes we still need actual scene content.
3. Clouds currently use a fixed, manually tuned procedural 3D field,
   six samples, sun-based lighting heuristic and horizon fade. There is no
   shadowing onto geometry, no cloud self-shadow ray, no weather animation,
   no world-space camera XZ origin, no wind or material/texture authoring,
   no adaptive step counts or temporal reprojection.
4. The cloud volume is a fixed shader preset, not a production
   `VolumetricCloud` ECS component. Height fog's start/second layer and
   actor-level parameter editing are not yet connected to Scene authoring.
5. Both features remain separate from true H3.5B RGB aerial perspective,
   terrain lighting, H4 sky IBL, shadow maps and physically calibrated
   color management; avoid double-applying fog when these systems later
   unify under one depth-aware composition.
6. Optimize real 4K/5K performance and verify against a visual reference
   scene once new graphics features are production candidates.

Everything is currently local, uncommitted and unpushed.

## Final test/build acceptance

Final 2026-11-23 results: the complete **Release** CTest registry contained 81 tests, of which **80 enabled tests passed** and one Intel Vulkan-iGPU test remains intentionally disabled. For stable Windows GPU wrappers, 78/78 non-D3D12 entries passed in one run and the two D3D12 RHI entries passed individually (14.67s and 12.75s). Five targeted H3.6/H3.5/atmosphere tests passed **5/5 in both Release and Debug**; Debug native harness/atmosphere/interactive application compiled successfully. The final **Release interactive executable** was rebuilt after the last weather-shader modifications, so restarting the demo loads H3.6A. Native SPIR-V source/binary sync and `git diff --check` pass; only expected Windows LF/CRLF conversion warnings. No commit or push.

## H3.6A.1 visual/throughput refinement — 2026-11-23

A visual inspection of a real 3200×1859 demo screenshot revealed three
weaknesses: one near-continuous, streaked cloud sheet; an almost uniform gray
lower atmosphere; and a title showing "1 fps (on-demand)". The last figure is
an on-demand frame-count readout rather than a calibrated continuous renderer
benchmark; it does not establish actual sustained 1 FPS.

**Implemented**, with unchanged Scene Sun/physical sky LUT path and still no
procedural terrain or planet-ground mesh:

1. **Natural-looking fog transition:** the 12 midpoint fog steps in the
   *sky-background shader* are replaced by an **analytic exponential-density
   optical-depth integral**, including the constant sea-level-density branch
   below the reference ground datum. The bounded virtual horizon now spans
   up to 18 km; fog color additionally darkens gradually with downward view
   angle instead of giving the entire lower hemisphere the same gray.
   This is still a visual-background approximation, **not** full scene-depth
   exponential fog over arbitrary PBR objects.
2. **Distinct cloud clusters:** a multi-scale, low-frequency 2D weather map
   and a six-step altitude-profile ray march replace two expensive 3D
   eight-corner noise evaluations at each of ten steps. This produces larger
   clear-sky openings and patchier cloud outlines, while preserving
   volumetric layer integration. The weather map remains camera-origin-locked
   in this preview; physical wind/advection, world-space camera XZ, adaptive
   ray-march steps, soft cloud self-shadows and cloud shadows on geometry
   are still unimplemented.
3. **Deterministic GPU noise:** replaced floating fract/dot hash with
   integer-coordinate hash to remove visible backend cloud-boundary drift.
   On initial refined captures, one cloud edge differed by 23 levels across
   APIs at eight adjacent pixels. After the hash change and recompilation,
   **maximum cross-API RGB channel difference is 1** over all weather modes,
   with mean difference under 0.008/channel. Existing strict test thresholds
   were **not relaxed**.
4. **More honest visual testing:** the permanent
   `renderer_horizon_weather_fog_clouds` gate now also rejects a perfectly
   overcast or perfectly empty upper sky by measuring patch coverage, and
   rejects a flat gray lower half by measuring downward luminance change.
   The analytic CPU reference `EvaluateExponentialHeightFogAnalyticV1`
   is compared with the existing 64-step numerical integration across
   altitude, look direction and distance combinations.

Real Release D3D12 and Vulkan images, test result in
`build/black_horizon_weather_refined_Release/weather_acceptance.json`:
- Cloud-affected top 30%: **~34.37%** of pixels (threshold >12 in any RGB
  channel), leaving clear blue-sky gaps.
- Fog downward luminance difference: **25 levels** between two unobstructed
  lower-sky sample rows.
- No fog lower-region black fraction: **60.3386%**; fog enabled **0%**.
- Center sphere reference pixel: unchanged across fog/cloud toggles.
- All four modes (off/fog/clouds/both), live same-renderer toggles, retained
  atmosphere LUT build counters, canonical SPIR-V sync and D3D12/Vulkan parity
  passed the expanded real GPU gate.
- This is a **quality/complexity improvement**, not an audited high-resolution
  GPU performance improvement. Optimize 3200×1859 or larger with meaningful
  GPU timestamps and stable hardware conditions before claiming real FPS gains.

Captured reference image:
`build/black_horizon_weather_refined_Release/d3d12/weather_both/capture-0.png`.

There are **no** cloud shadows, texture-authored weather systems, sky IBL, or
volumetric fog on the actual spheres or external meshes as of this slice.

## H3.6A.1 final build/test acceptance (qualified)

- Release whole-project `ALL_BUILD` succeeded. CTest registry: **81 registered,
  80 enabled, 1 deliberately disabled Vulkan-iGPU**.
- Main Release CTest batch excluding the two slow D3D12 RHI wrappers:
  **78/78 enabled PASS**. Isolated NVIDIA D3D12 RHI test: PASS.
- Isolated Intel D3D12 RHI test: **first run failed with a Windows access
  violation during process teardown**, after all GPU pixel/fence/timestamp
  assertions and 30 rendered frames were reported successful. An immediate
  isolated rerun **passed**. This is a known intermittent test-harness/driver/
  resource-lifetime issue, **not** a clean first-attempt green; the underlying
  teardown bug has not been claimed fixed. See `docs/KNOWN_FAILURES.md`.
- All five targeted atmospheric/H3.5/H3.6 Debug CTests: **5/5 PASS**.
  Targeted Debug binaries (native QA, atmosphere, interactive app) built.
- Canonical HLSL/GLSL-SPIR-V shader path validated. Exact raw D3D12/Vulkan
  scene comparisons: **max channel difference 1** in all four fog/cloud
  combinations; real-time toggles reproduce static captures and leave
  physical atmosphere LUT revisions unchanged.
- No independently calibrated full-resolution FPS speedup was established.
  The 1 FPS label in the provided window screenshot says **on-demand**;
  this app measures frames rendered when dirty, so the label is not a
  continuous GPU throughput benchmark.

Work remains local, uncommitted and unpushed.
