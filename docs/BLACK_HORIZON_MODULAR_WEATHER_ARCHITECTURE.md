# Black-Horizon — Modular Fog & Cloud Architecture (ADR, 2026-11-23)

## Authored backdrop is not a weather provider (2026-12-20)

The optional BakedSkyLayerV1 is rendered in the sky background slot. It does not enter the density/lighting provider registry or ray-march depth-aware volumes. Continue using this ADR for participating media; do not replace its provider contracts with display RGB.

[Project Horizon cumulus guide](PROJECT_HORIZON_CUMULUS_SKY.md)

> **2026-11-29 implementation reconciliation:** Original ADR remains the design authority. The previously design-only provider contracts now have implementations: H3.6B Scene-owned weather registry, analytic height fog, native HDR depth composition and local/planetary cloud paths. Extensibility does not imply all provider types are implemented. See [current status](CURRENT_STATUS.md) and [Horizon findings](PROJECT_HORIZON_FINDINGS.md).

## Implementation and tests

The [weather registry](../engine/black_horizon_weather_environment.h) separates fog, cloud density and cloud lighting. Look for `FogModelV1`, `CloudDensityProviderV1` and `CloudLightingProviderV1`. The [foundation tests](../tests/black_horizon_weather_foundation_tests.cpp), [composition tests](../tests/black_horizon_weather_composition_tests.cpp) and [graph tests](../tests/black_horizon_weather_graph_tests.cpp) cover distinct parts of that contract. A passing CPU test does not qualify a GPU path or establish visual acceptance.

The original requirements below describe the intended design. Check each provider against its implementation before assuming support.

## Non-negotiable requirement

Black-Horizon shall support **multiple interchangeable fog models and cloud models**, including mixed layered configurations. It shall not embed one fixed exponential-fog algorithm or a single procedural cloud shader as the only representation. New models must be addable without rewriting the Scene, Renderer, FrameGraph, material systems or the physical sky. Any existing experimental shader is a prototype, not the permanent architecture.

"Support all types" means an **extensible capability architecture**, not a false claim that every future type is already implemented or guaranteed by v1. Each implementation must declare which renderer features, platforms and quality levels it supports.

## Proposed module boundaries

1. **Scene-owned WeatherEnvironment:** data-driven ordered lists of FogLayer and CloudLayer *instances*, each with a stable type identifier, enabled flag, transform/bounds (when applicable), parameters, time/wind settings, priority, blend policy, and serialization/schema version. No direct D3D12/Vulkan objects in Scene data.
2. **FogModel interface:** validated parameters and a backend-independent optical model for extinction, in-scattering, phase or directional response, height/distance dependence, local volume geometry, and optional temporal behavior. It provides opaque-surface, atmosphere-background and camera-ray integration requirements without hardcoding how rendering passes are scheduled.
3. **CloudDensityProvider interface:** maps 3D world position, time and weather controls to density/type/phase inputs. Procedural noise, 3D texture, authored weather map, sparse voxel and simulation-backed fields are interchangeable density providers. **CloudLightingProvider** handles Sun transmittance, sky ambient, self-shadowing and approximated multiple scattering independently of cloud shape.
4. **WeatherRenderer/FrameGraph adapters:** query fog/cloud capabilities, schedule appropriate depth-aware HDR, froxel/volume, cloud ray-march, reprojection/composite and shadow passes. Each module declares required data (depth, normals, motion, Sun/sky LUTs, shadows) and quality/memory budget. Backend-neutral RHI resource descriptors must work on D3D12 and Vulkan.
5. **Shared physical integration:** one world-meters scale, sky atmosphere and authoritative Sun, linear HDR radiometry, transmittance/scattered-light composition, proper depth order, and explicit overlap rules to prevent double fogging or fog/cloud/sky over-application. Physical sky, fog, cloud density, cloud lighting, and environment reflections remain independent replaceable systems.
6. **Extensibility and validation:** type registry with versioned parameters, capability negotiation and graceful fallback; no renderer switch-case that must be edited for every new model. Diagnostics and Black-Lab per-layer isolation, pairwise combinations, dynamic switching, deterministic replay, camera flight through volumes, edge-case numerical constraints, D3D12/Vulkan parity, high-resolution GPU performance and leak/fence testing.

## Target fog model families (not a claim of current implementation)

- Exponential height fog, including multiple density layers.
- Linear, exponential, and exponential-squared distance fog for compatibility/content.
- Physically integrated aerial perspective / atmospheric scattering.
- Volumetric froxel fog with lighting, local lights and shadows.
- Local bounded fog/mist volumes; ground fog and valley fog.
- Participating dust, smoke, haze and weather effects.
- Underwater absorption/scattering as a separate compatible participating medium.
- User-authored/custom fog models through a validated extension contract.

## Target cloud model families (not a claim of current implementation)

- Lightweight layered sky/cloud cards for low-end devices.
- 3D ray-marched stratiform, cumulus, cumulonimbus and cirrus profiles.
- Procedural Perlin-Worley and weather-map-driven cloud fields.
- Authored 3D texture and sparse-voxel cloud volumes.
- Simulation-driven/advection-based weather clouds, with wind and time.
- Mixed cloud decks at different altitudes and independent coverage/lighting.
- High-quality self-shadowing, cloud shadow maps, sky ambient and approximate multiple scattering, with configurable lower-cost modes.
- Custom cloud-field/lighting providers without changing shared renderer architecture.

## Composition and layering rules

- Multiple fog layers and cloud layers can coexist with independent masks, bounds, priorities and animation.
- Render must remain consistent when modules are disabled, removed or reordered according to documented blending semantics. No silent additive over-brightening or double counting extinction.
- Fog must use *actual geometry depth* for surfaces, not only a fixed virtual background path. Clouds must use world-space coordinates and respect camera motion.
- Environment effects must not rely on arbitrary sky-color painting or on adding terrain as an invisible workaround.
- Modular does **not** mean one rendering pass per effect is mandatory; FrameGraph can combine compatible passes for performance without violating each model's ownership, independent toggles or testability.
- Never confuse appearance presets ("sunny", "storm", "low fog") with simulation model types. Presets configure registered modules; they are not new hardcoded renderer branches.

## Phased implementation and acceptance

**Foundation:** define stable Scene/config schema, FogModel and CloudDensityProvider/CloudLightingProvider contracts, resource capabilities, and a minimal pair of interchangeable test models. Include one no-op fog and one no-op cloud module to verify fallback.

**First functional milestone:** production depth-aware exponential fog and one genuinely 3D cloud field, both independently selectable with actual Sun/sky lighting. Test on D3D12/Vulkan. Preserve existing H3.6 prototype as an opt-in reference until replacement is visually and numerically validated.

**Next:** multi-layer fog/stacked cloud decks, local volume bounds, animation/wind, cloud shadowing, authored 3D texture and a cheaper quality provider.

**Advanced:** sparse voxel/simulation-backed providers, temporal reprojection, adaptive ray-march quality, robust transitions between representations and user-facing authoring.

For every new provider: CPU contract tests, shader-source/SPIR-V consistency, physical/numerical checks, per-layer render isolation, interleaving/ordering tests, camera-flight stress, GPU resource lifetime, D3D12/Vulkan visual parity, and performance/memory thresholds **before** calling it production-ready.

## Constraints and current status

- The rejected procedural terrain workaround **must not be restored** to resolve fog/cloud rendering problems.
- Existing H3.6A/H3.6A.1 weather effects are experimental **sky-background-only** first slices, **not** a general modular system yet.
- The user's last screenshot showed overly graphic cloud shapes and unsatisfactory fog: **research/architecture mode is active**, and further threshold tweaking is not an adequate substitute for the above module system.
- This document records direction only. There is **no feature-completeness claim, no code implementation, no performance result**, and no authorization to commit/push.
