# Black-Horizon H3.6B: Scene weather foundation (2026-11-23)

Status: CPU data/contracts implementation, **not yet HDR composition or actual cloud rendering**.

## Purpose and ownership

The backend-independent `WeatherEnvironmentV1` lives in Scene and has its own isolated WeatherRevision. It stores an ordered collection of FogLayerV1 and CloudLayerV1, with stable ASCII IDs, provider IDs/versions, enabled flags, priority, blending declaration, bounded origin/box placement, wind and time offset. Scene holds no GPU resource or provider implementation. Existing H3.6A.1 renderer weather flags remain independent and unchanged.

## Contracts

`FogModelV1`, `CloudDensityProviderV1` and `CloudLightingProviderV1` are independent CPU interfaces. An instance-owned registry maps stable provider IDs to versioned implementations. Unknown providers, bad versions, invalid fields and duplicate layer IDs fail closed, even in disabled layers. Built-ins: `fog.none`, `fog.height.exp` (existing analytic optical-depth model, five float parameters), `cloud.density.none` and `cloud.lighting.none`. External providers can register their own implementations. GPU capabilities, volumetric shaders and compositor behavior are **not yet implemented**.

## Configuration schema

`SerializeWeatherV1` and `DeserializeWeatherV1` use a strict, bounded, deterministic text stream headed `BLACK_WEATHER 1`. Floats serialize as 8-digit IEEE-754 hexadecimal bit patterns, preserving exact finite values. The format accepts at most 32 layers total, 16 floats per provider parameter set, 64-byte ASCII identifiers and 32 KiB input. Parser output is transactional and rejects trailing content. The schema is version 1 only; new schemas will require explicit migration functions. This is a serialization contract, not a production editor file format.

## Explicit limits

- Priority and blend mode are declarative, not active HDR blending.
- Placement stores axis-aligned local bounds with origin, not rotation/scaling or a general transform hierarchy.
- Wind/time is authored data only; providers may read time, but Scene doesn't animate it.
- No provider GPU dispatch, backend capabilities, texture allocation, new clouds or fog over surfaces are claimed.
- No attempt was made to render or visually approve weather as part of this milestone.

## Tests

`black_horizon_weather_foundation` covers no-op providers, custom density registration/versioning, analytic fog evaluation, provider failures, mixed layer serialization, exact round-trip, malformed input, duplicate IDs, invalid bounds/NaNs, and isolated Scene revision behavior. Existing `scene` test remains separately registered.

## Next

Specify GPU feature/capability handshake and HDR depth-aware composition rules, then build a CPU golden reference for transmittance and in-scattering with overlapping volumes. Only after this, add an opt-in experimental renderer adapter using actual scene depth, first on D3D12 then Vulkan, with raw pixel comparisons. Preserve existing prototype and other worktree edits; no commit/push without approval.
