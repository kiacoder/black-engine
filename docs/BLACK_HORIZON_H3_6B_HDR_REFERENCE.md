# Black-Horizon H3.6B-002 — HDR weather CPU reference (2026-11-23)

**Status:** implemented CPU-only reference compositor and tests. **No GPU weather pass, visuals, or full-renderer benchmark are claimed.** All changes remain local and uncommitted.

## Implemented

- `engine/black_horizon_weather_composition.h/.cpp`: `EvaluateWeatherHdrReferenceV1` for one pre-weather HDR camera ray, with validated forward-Z scene depth, explicit sky/opaque distinction, world-space ray and bounded fog volume intersection.
- `engine/black_horizon_weather_environment.h/.cpp`: added optional `FogRayV1::startDistanceMeters` to evaluate bounded subsegments without moving the fog's camera-relative start/max distances.
- `engine/black_horizon_weather.h`: fixed exact ground-datum upward rays erroneously using sea-level density throughout.
- `tests/black_horizon_weather_composition_tests.cpp`: forward-Z depths, oblique rays, sky, bounded regions, overlapping fog, disabled/no-op providers, invalid-mode/NaN fail-closed behavior, and independent 8192-sample numerical integration over different heights/ray directions.

## Depth contract

Input depth is forward-Z [0,1], with finite positive near `n` and finite `f>n`. For an opaque pixel, the axial view distance is `n*f/(f-z*(f-n))`. The world-ray distance is axial distance divided by `dot(unitRay, cameraForward)`; off-axis rays are longer. Sky is designated by `hasOpaqueSurface=false` (not inferred from z=1), using a separate finite integration horizon. All distances use world meters.

## Optical composition

Clipped physical fog layers independently produce transmittance `Ti`; total `T=product(Ti)`, equivalent to adding optical depths for overlapping extinction fields. Input must be *pre-weather* linear HDR. Constant nonnegative source radiance S produces `Lout=T*Lscene+(1-T)*S` once, before tone mapping. This is an explicitly bounded, constant-source approximation, **not** a physically complete multiple-scattering solution, directional phase function, cloud shading or sunlight occlusion. `Replace` and enabled non-noop cloud types are rejected until their contracts are implemented. On failure, caller's output is untouched.

## GPU integration boundaries

Current renderer still allocates its scene depth with DepthStencil usage only, and the existing HDR tone-map pass reads only scene color. **Since this CPU reference was written, H3.6B-004 implemented and GPU-tested native sampled D32 on both APIs.** That does not mean the current Scene renderer samples its depth or implements the weather pass. See [D32 milestone](BLACK_HORIZON_H3_6B_SAMPLED_DEPTH.md).

Safe future path: capability test for sampled D32, explicit FrameGraph depth `ShaderRead` transition and a separate HDR weather-color attachment; then tone-map weather-color. Keep the existing no-weather route unchanged. Avoid reading/writing the same graph texture within a pass; ensure actual camera projection and Vulkan clip-Y orientation are applied when reconstructing world rays. Test on D3D12 and Vulkan with hardware readback and cross-API pixel parity before calling it a renderer milestone.

## Latest verification

Release focused build and CTest **5/5 PASS** and Debug focused build and CTest **5/5 PASS**, including black_horizon_weather_composition, black_horizon_weather_foundation, black_horizon_atmosphere, black_horizon, and scene after fixing the datum-upward fog bug. A full whole-engine suite was **not** run at this stage. The separate later FrameGraph contract records 7/7 CPU-focused Debug and Release checks.
