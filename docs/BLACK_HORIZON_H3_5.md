# Black-Horizon H3.5A — Direct Sun atmospheric extinction (2026-11-23)

> **2026-11-23 documentation navigation note:** This is **dated milestone / test-probe evidence**, not the latest whole-engine status. Use [CURRENT_STATUS](CURRENT_STATUS.md) for versions and qualified 81-test registry, [NEXT](NEXT.md) for active research, and the [modular-weather ADR](BLACK_HORIZON_MODULAR_WEATHER_ARCHITECTURE.md) for approved **design only**. Earlier pass counts are valid for their dated checkpoint, not automatically for the current worktree.


**State:** implementation complete; targeted Release verification passed. Full
Debug/Release whole-project regression is tracked in Desktop/work.md and the
final acceptance update below.

## Goal and implemented behavior

The accepted H3.1–H3.4 Earth-like atmosphere already produces
transmittance/multiple-scattering/sky-view LUTs and a physical sky plus Sun
disk. H3.5A extends **surface direct-Sun lighting**, not merely sky
background radiance.

- `AttenuateSceneSunAtCameraAltitudeV1` is a transactional, backend-neutral
  CPU oracle that integrates the existing 64-sample, RGB
  `EvaluateAtmosphereTransmittanceToSpaceV1` along the real Scene Sun direction.
  At night, the planet occludes the Sun. The original Scene lighting remains
  unmodified. Disabled atmosphere retains the original light.
- `Renderer::PrepareAtmosphereFrame` calculates camera altitude first.
  `PrepareSceneLightingBuffer` keeps an **unattenuated authoritative
  Scene Sun** per-frame-ring uniform for the atmosphere sky/solar disk and a
  separate fence-safe **surface direct-Sun ring buffer** for classic lit meshes
  and all four textured/normal/emissive material pipeline families.
  Changes in camera altitude or atmosphere physics update the surface pack;
  the sky LUTs keep their established cache invalidation policy.
- In the native Vulkan path, positive-height viewport maps clip-space Y
  downward. Scene geometry already compensates independently. For atmosphere
  fullscreen vertex rays, the view-ray vertical component is now negated only
  for Vulkan, preserving the LUT UV semantics and aligning the *real*
  D3D12/Vulkan sky output without post-flipping images.

## Validation

- CPU physics checks: atmosphere disabled identity; daylight spectral
  attenuation; low-Sun warming/dimming; reduced extinction at high altitude;
  solid-planet night occlusion; invalid altitude rejected transactionally.
- Native `black_lab_native sun_coupling` real three-frame HDR fixture draws
  an opaque camera-facing matte box. D3D12/Vulkan center RGB:
  - physical atmosphere disabled: **199,198,198**;
  - physical atmosphere enabled, daytime: **198,195,190**;
  - Sun below horizon, direct irradiance blocked: **15,15,15**.
  The remaining low nonzero nighttime RGB is from the currently limited
  classic PBR preview/material response; this is not proof of realistic night
  environment lighting.
- Three-frame **full image** D3D12/Vulkan parity in the 624×441 fixture:
  no-atmosphere and night captures exact, daytime atmospheric frame
  RGB mean absolute errors per channel ~**0.008, 0.009, 0.006**.
- `tools/black_horizon_h35_verify.py` saves real images, complete manifests,
  difference images and a machine-readable acceptance report.
  `renderer_horizon_h35_sun_coupling` CTest exercises both backends, not only
  isolated CPU math. It never fixes a mismatch by flipping screenshots.
- Initial Release ALL_BUILD and 8 focused CTest cases passed, including
  H3.4 HDR scene tests on D3D12/Vulkan, Vulkan PBR material tests,
  cross-backend screenshot parity, CPU atmosphere and the new H3.5 fixture.

## Honest boundaries and follow-up

**H3.5A is not all of H3.5/BH-040.**

1. Current direct irradiance uses **camera-reference altitude** uniformly
   across the nearby scene. A landscape spanning large altitude ranges
   needs per-surface transmittance lookup/shader evaluation.
2. No distance-dependent **aerial perspective** over scene geometry exists
   yet: a proper in-scattering/transmittance volume or per-pixel equivalent
   and compositing on HDR surfaces remains the next horizon feature.
3. No filtered diffuse sky irradiance, GGX prefiltered environment IBL,
   physically correct night/moon/stars, real Sun shadows, local lights, or GI
   are established by this patch.
4. The same Scene Sun is used, and the sky is no longer inverted on Vulkan,
   but visual quality still needs real scenes and Black-Lab image review.
5. Sky LUT generation is still resource- and revision-cached as before; the
   CPU 64-sample direct-Sun integral runs per active atmospheric frame,
   a bounded and measurable first implementation rather than the final
   GPU-material-per-pixel solution.

## Developer commands

From your Black Engine repository root:

```powershell
cmake --build build --config Release --target ALL_BUILD
ctest --test-dir build -C Release -R "black_horizon_atmosphere|renderer_horizon_h35_sun_coupling|renderer_hdr_scene|renderer_hdr_material" --output-on-failure
python tools/black_horizon_h35_verify.py --exe build/Release/black_lab_native.exe --output build/h35_manual
```

No automatic commit, push, reset, or public release.

## Whole-engine verification (2026-11-23)

After H3.5A was implemented, the complete Release `ALL_BUILD` and Debug `ALL_BUILD` succeeded. CTest registered **78 entries** with **77 enabled** and one intentionally disabled Vulkan-iGPU entry. In Release, all **77/77 enabled** tests passed using 75 non-D3D12-wrapper tests together and the two known-slow D3D12 RHI wrappers isolated. In Debug, all **75/75 enabled** non-wrapper cases passed, including full Black-Lab research QA and the new H3.5 full-image sunlight test; the isolated D3D12 wrapper results are separately recorded in `Desktop/work.md`. `git diff --check` had no whitespace errors (only Windows LF/CRLF warnings). No commit/push.

**Final Debug acceptance:** Debug `ALL_BUILD` passed. `ctest -C Debug -E '^rhi_d3d12(_igpu)?$'` passed all 75 enabled checks in that batch (one disabled Vulkan iGPU), and the isolated `rhi_d3d12` test passed in 63.93 seconds and `rhi_d3d12_igpu` in 65.53 seconds. Combined with the complete Release checks, **77/77 enabled CTests passed in both Debug and Release** (78 registered, one deliberately disabled) for the H3.5A worktree. The full new H3.5 multi-frame GPU image parity gate passed in both configurations. This is acceptance of H3.5A's bounded camera-reference atmospheric surface lighting, not H3.5B aerial perspective or H4 IBL.

## Interactive manual walkthrough (2026-11-23)

`apps/engine/main.cpp` now supports an **opt-in physical atmosphere** in its existing interactive Horizon material showcase through `BLACK_ENGINE_ATMOSPHERE=1` (the default/no-flag showcase is unchanged). Double-click repo-root `run-black-horizon.cmd` for Release D3D12 with `BLACK_ENGINE_DEMO=horizon`, `BLACK_ENGINE_BLACK_HORIZON=1`, `BLACK_ENGINE_ATMOSPHERE=1`, `BLACK_ENGINE_FRAME_GRAPH=1`, `BLACK_ENGINE_HDR_SCENE=1`, and exposure `4`. Or execute `run-black-horizon.cmd vulkan` for Vulkan. Controls: WASD horizontal flight, Space up, Ctrl down, hold right mouse to look, T to toggle mouselook, Esc release, I invert Y, L compatibility mouse. The application is a **fixed five-sphere scene**, not an editor/import workflow. Release target compiled, H3.5 GPU and showcase targeted CTests 2/2 PASS, and a live D3D12 GUI process was verified responding. Changes are local/uncommitted.

## Free-flight below ground fix — November 23, 2026

**User-reported interactive bug:** flying into the lower portions of the showcase spheres (or moving below `SceneAtmosphereV1::worldGroundY`, default y=0) raised the fatal dialog `Black-Horizon atmosphere camera altitude must be inside the atmosphere`. The free camera never had a collision/altitude floor: the atmospheric ray model was mistakenly treating the **camera's unrestricted world Y** as a hard valid-physics requirement.

**Fix:** `ResolveAtmosphereCameraAltitudeV1` validates numeric inputs and atmosphere settings, then clamps only the atmosphere's *reference sampling altitude* into [sea level, safely inside the outer boundary]. It leaves the world-space view/camera/geometry and rendering transforms completely unchanged. The near-top limit accounts for float precision at planetary radii. Rendering underground uses a ground-level atmosphere approximation rather than simulating physically accurate subterranean scattering; this is intentional for editor/demo free flight. Invalid NaN/Infinity inputs still fail transactionally.

**Regression:** added CPU tests for normal, slightly negative, deeply negative, above-atmosphere, nonfinite and invalid-settings cases. Added real native GPU `camera_boundary` mode, measured atmosphere reference height, and cross-backend/full-frame return-path oracle `tools/black_horizon_camera_boundary_verify.py`. Permanent CTest `renderer_horizon_camera_boundary_flight` runs D3D12+Vulkan at world Y `[1.36, 0.35, -0.40, -1.25, 1.36]` while requiring successful GPU readbacks and the original viewpoint to be reproducible after returning. Both APIs passed; cross-API maximum mean RGB difference ~0.006768 in the initial manual Release acceptance. The rebuilt Release interactive executable launched and was verified responsive. Full Release/Debug regression status is tracked in `Desktop/work.md`.

**Final camera-flight acceptance:** Fixed Release `black_engine.exe` launched and verified responsive. All four focused H3.5/Black-Lab CTests passed on **both Debug and Release**. Full Release CTest registry now has **79 registered / 78 enabled PASS / 1 intentionally disabled Vulkan iGPU**; the two known-slow D3D12 RHI cases were isolated and passed (43.01s and 36.49s). Five actual camera heights per backend include negative world Y and a return to the starting view; cross-API image mean difference max 0.006768 in the initial manual run. No commit/push.

**H3.5B follow-on (2026-11-23):** The H3.5B.1 local aerial preview and CPU finite-path optical reference are now implemented as an opt-in classic GGX experiment with real D3D12/Vulkan near/far QA; see [BLACK_HORIZON_H3_5B.md](BLACK_HORIZON_H3_5B.md). It is not a final scene-wide fog/froxel pipeline.
