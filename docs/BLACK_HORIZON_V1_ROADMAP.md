# Black-Horizon v1 — production lighting roadmap

**Roadmap consolidation (2026-12-30):** [Black Forge](BLACK_FORGE_TASK_ROADMAP.md) is the unified development task inventory. This document retains detailed scope, original IDs and dated evidence; reconcile task status in the Forge. [Bug Towers](PUBLIC_ISSUES.md) remains separate.

## Preview delivery does not close weather gates (2026-12-20)

The playable mountain scene has the approved baked preset and typed scene controls. Live cloud lighting, general weather, alternate tone maps, D3D12 parity, reflections and cloud shadows remain open.

[Project Horizon cumulus guide](PROJECT_HORIZON_CUMULUS_SKY.md)

## Historical checkpoint — 2026-11-29

Modular provider contracts, depth-aware HDR fog and planetary cloud paths have advanced beyond the design-only historical stage below. Current Project Horizon includes optional analytic hemisphere lighting/specular and virtualized clipmap shadows; physical sky irradiance, filtered specular IBL, real scene reflections, bounded GI and production weather quality remain open. [Current status](CURRENT_STATUS.md) · [Demo evidence](PROJECT_HORIZON_FINDINGS.md). Scope charter remains authoritative.

---

## Historical material (retained; not current status)

**Reconciled 2026-11-23:** This is a **roadmap**, not the current acceptance ledger. The last pushed H3.4 [checkpoint](REPOSITORY_CHECKPOINT_2026-11-23.md) is historical; see [CURRENT_STATUS](CURRENT_STATUS.md) for live worktree and [NEXT](NEXT.md) for highest-priority work.

**Now implemented/tested, but bounded:** H3.4 HDR sky/Sun, H3.5A attenuated surface Sun, H3.5B.1 opt-in local classic GGX aerial preview, and H3.6A.1 **sky-background-only** fog/cloud experimental first slice. **The user rejected the latest weather visuals**; no production cloud self-shadowing, all-material depth fog or complete environmental IBL is claimed.

**Weather providers.** The [registry](../engine/black_horizon_weather_environment.h) separates fog physics, cloud density and cloud lighting. The [architecture decision](BLACK_HORIZON_MODULAR_WEATHER_ARCHITECTURE.md) also calls for independent layers, capability tiers and validated fallback. Each combination needs its own evidence.

**Current recommended phase order:** finalize architecture and feature/test contracts → production depth-aware fog and one genuine 3D cloud volume/lighting provider → multi-layer weather/shadows/wind/temporal quality → H4 filtered irradiance/GGX IBL and other Horizon One lighting scope. Historical roadmap milestones below retain original dates/acceptance meanings, not present CTest counts.

> **Scope authority (2026-11-21):** [BLACK_HORIZON_V1_SCOPE_CHARTER.md](BLACK_HORIZON_V1_SCOPE_CHARTER.md) is the decided v1 feature/release scope. This roadmap provides implementation details. In conflicts, the charter controls (especially bounded probe GI, no mandatory full volumetric clouds or Lumen-class GI, D3D12/Vulkan first, and Black-Mesh shading parity).

**Proposed:** 2026-11-21
**Project:** Black Engine / Black-Horizon
**Status:** engineering plan; not implemented by this roadmap
**Primary platforms:** native D3D12 and Vulkan; legacy backends must retain correct fallback
**Existing reference:** `docs/BLACK_HORIZON_BH001.md`

## 0. Vision and release contract

Build a cohesive, production-credible **real-time lighting renderer**, rather than independent visual shader tricks: environment with physical sun and sky; real direct and indirect illumination; shadows; PBR materials; coherent reflections; tone-mapped HDR; controllable lights, time of day and diagnostics; reliable Black-Mesh v1 integration.

A v1 release should support:
- One sun/directional light with day/night color and intensity, physically motivated atmospheric sky, aerial perspective.
- Sky-derived diffuse lighting and roughness-dependent specular image-based reflections.
- Multiple configurable point and spot lights (initially bounded/tiled or CPU-culled; no requirement for arbitrary million-light count).
- Stable directional cascaded shadows and practical point/spot shadow options; PCF filtering, bias controls, diagnostic views.
- Direct Cook–Torrance GGX, textured material inputs (linear base color, metallic, perceptual roughness, normal, AO, emissive), correct normal/tangent transforms, camera-correct BRDF view vectors.
- HDR scene color, exposure, display conversion and filmic tone mapping.
- Screen-space ambient occlusion (prefer GTAO) and a bounded indirect illumination implementation (see BH-090), with honest limitations.
- Uniform lighting semantics on classic meshes, hardware-instanced meshes, and Black-Mesh resident/streamed geometry.
- Authorable environment, material and lighting settings, save/load, debug displays, visual regression tests, performance budgets and cross-API parity.

**Not required for v1:** Lumen-equivalent fully dynamic arbitrary multi-bounce GI; ray/path tracing, hardware RT requirement; virtual shadow maps equal to UE's; spectral renderer; volumetric ray-marched clouds; atmospheric weather simulations; 100% of legacy/web backends with identical quality. These are future tiers/v2+.

## 1. Current audited foundation (2026-11-21)

From source and `BLACK_HORIZON_BH001.md`: CPU/GPU direct GGX, 64-byte directional light block, 32-byte per-mesh material, mesh-normal stream, 48-byte inverse-transpose normal matrix, D3D12/Vulkan pixel parity and an opt-in classic mesh preview with `BLACK_ENGINE_BLACK_HORIZON=1`. A deterministic five-sphere showcase exists. The legacy main path is unlit by default, and Black-Mesh atlas/streaming is unlit. Preview lighting uses fixed constants, simplistic view direction and analytic reflection cards; it has no real sky/IBL/shadows. RHI v2.3's graphics shader bindings remain specialized, and Frame Graph v0.3 has a narrow 2D scene/offscreen/copy path. No general graphics sampled-texture/sampler/UBO/SSBO descriptor path has been established.

**Known risk:** Existing Vulkan lighting push constants use 64-byte WVP + 64-byte light + 48-byte normal matrix + 32-byte material = 208 bytes; below-capability Vulkan devices correctly refuse. Growing the lighting system with more push constants is NOT viable. Replace with validated descriptors/constant buffers, retaining old ABI during transition.

Preserve existing uncommitted Black-Mesh changes. Do not reset, clean, commit or push without approval.

## 2. Design rules

1. **One coherent scene representation:** `LightingEnvironment`, `SunLight`, `PointLight`, `SpotLight`, `MaterialInstance`, `AtmosphereSettings`, `EnvironmentMap`, `ShadowSettings` are data, not per-backend code. Keep defaults and migrations versioned. Scene assets own inputs; renderer owns GPU caches.
2. **Backend-neutral contracts, backend-specific implementation:** D3D12/Vulkan first, explicit capabilities and clean opt-out on other APIs; never silently claim unsupported lighting.
3. **Pass graph:** declared resource reads/writes, attachment/sampled transitions, clear handling, in-flight lifetimes and hazard validation. No ad hoc textures that bypass the graph.
4. **Linear HDR lighting:** physical-ish illuminance conventions with explicit calibration; avoid mixing shader lux with arbitrary 0–1 values. Scene-referred output -> exposure -> tone mapper -> sRGB display output. Background sky uses same exposure.
5. **Coordinate contract:** existing row-vector matrix convention, world-space normals and positions, reversed-Z decision explicitly recorded, consistent camera->surface vs surface->camera vectors, Vulkan framebuffer origin and clip conventions tested.
6. **Performance tiers:** Full D3D12/Vulkan, reduced static environment fallback for lesser backends; capabilities checked before scene activation.
7. **Visual tests + correctness tests:** unit, shader readback, CPU/GPU reference, cross-API image diff, capture diagnostics and deliberate performance benchmarks. A passing CTest alone is not visual acceptance.
8. **Black-Mesh stays modular:** virtual geometry supplies geometry/material attributes and shadow-caster submissions through stable interfaces; lighting never owns page residency/culling internals.
9. **No unbounded complexity disguised as v1:** hardware ray tracing, arbitrary global multi-bounce GI, dynamic volumetric clouds postponed unless core gates and budgets are demonstrably met.

## 3. BH-010 — RHI + frame graph for a lighting renderer (first)

**Goal:** Full resource binding foundation before atmosphere or shadow code.
- Define `GraphicsResourceBindingLayout` or equivalent: per-frame constant buffers, per-view, per-light structured buffers, per-draw material and transforms, sampled 2D/cubemap textures, comparison samplers, ordinary samplers, depth sampling.
- Implement immutable or fence-safe graphics descriptor snapshots: D3D12 CBV/SRV/UAV/sampler heaps and root signatures; Vulkan descriptor set layouts, pools, versioned sets and pipeline layouts. Validate shader/register-space/location mapping. Avoid expanding push constants past Vulkan guaranteed minimum.
- Texture dimension: 2D array, cubemap (6 faces), mip levels, optional 3D LUT, formats `RGBA16F`, `RG16F`, `R11G11B10F` if supported, shadow depth formats and compare sampling. Support layers/subresources, mip generation, sampled depth.
- Frame graph expands to scene depth, shadow passes, sky/transmittance LUT compute, sky view, light pass, HDR color, post/exposure/display; cross-pass resource lifetime and fences; resize/recreate.
- Standard shader build from versioned HLSL+GLSL modules with deterministic SPIR-V generation and reflection checks; remove exact-source hand registration as the long-term shader system.
- Tests: invalid-binding rejection, missing descriptor failure, GPU texture sampling pixel oracle, shadow-depth comparison, array/cubemap sampling, resource transitions, pipeline lifetime, D3D12/Vulkan parity.
**Exit:** a test draws from an HDR environment cubemap and sampled shadow depth on both native APIs without modifying old unlit behavior.

## 4. BH-020 — HDR + camera-correct shading

- Scene color `RGBA16F` or chosen HDR format, depth with documented precision convention.
- Per-pixel world position or position reconstructed from depth; camera position/world inverse matrices; view vector normalized from camera to surface; correct motion and instancing transforms.
- Exact linear/sRGB texture handling, PBR base color linearization, sRGB output transfer, exposure EV100 controls, manual exposure then histogram-based auto exposure; prevent NaN/Inf/hot pixel issues.
- ACES-fitted or similarly documented tone mapping (avoid confusing a fitted approximation with official ACES reference), optional highlight rolloff, dithering.
- Background sky must be rendered scene-referred before display transform.
- Tests: sun/sky exposure response, readback at known HDR radiance values, D3D12/Vulkan pixel parity, 3200x1859 resize.
**Exit:** camera orbit changes specular correctly, bright sun does not clip scene HDR prematurely, tone mapping and display are stable.

## 5. BH-030 — editable Sun + local light actors

- `SunLight` directional orientation, angular diameter, lux/color temperature, cast shadows, atmospheric flag, active state. Derive view-direction-to-sun and sunlight propagation consistently.
- Bounded `PointLight` (lumens/candela or clear intensity convention), `SpotLight` (inner/outer cones), distance attenuation and optional color temperature; physically motivated falloffs and threshold/cluster culling with no magic additive ambient.
- Scene `LightingEnvironment` serialized, reset/duplicate/disable, change tracking, GPU upload with uniform buffers and material/light binding versions.
- v1 scale: up to a practical bounded number of local lights, increase later via tiled/clustered shading once correctness holds.
- Tests: sun orbit, two light shadow interactions, spotlight cutoff, inverse-square attenuation, invalid settings, live author edits.
**Exit:** no hardcoded preview sun/material, scene authoring drives real GPU state.

## 6. BH-040 — procedural sky and physical atmosphere

**Reference:** Sébastien Hillaire, *A Scalable and Production Ready Sky and Atmosphere Rendering Technique* (EGSR 2020), plus Eric Bruneton's physically based atmospheric scattering model. Design inspired by papers; no claim of verbatim Unreal implementation.

- First ship a correct sky background pass and optional HDRI/cubemap fallback with zero parallax/infinite depth and correct horizon orientation.
- Planet center/radius, atmosphere top radius, Rayleigh scattering, Mie scattering and anisotropy, ozone absorption, scale heights, ground albedo, sun angular radius, altitude camera position.
- LUT pipeline: transmittance 2D, multiple scattering approximated 2D, sky-view 2D, aerial perspective 3D froxel/LUT. Shader sampling and parameter invalidation, separate static-from-dynamic LUT update cadence.
- Sky color and visible disk coupled to the same sun that lights objects; atmospheric transmittance colors/dims direct sunlight at sunset, sky irradiance changes coherently.
- Camera-ground and high-altitude modes; handle horizon numerical stability, underground/above atmosphere edge cases, temporal update caching.
- Tests: zenith/horizon radiance nonnegative and finite, dawn/day/dusk/night transitions, sun elevation monotonic tests where appropriate, D3D12/Vulkan LUT and image-diff, GPU timing.
**Exit:** real blue sky/red sunset, moving sun disk, aerial perspective and matching sunlight/sky colors.

## 7. BH-050 — skylight + image-based lighting (major visual milestone)

- Capture/reuse sky radiance into a cubemap or generate from analytic sky LUT, optionally load HDRI.
- Diffuse environment irradiance by cosine-convolution cubemap or spherical harmonics.
- Specular GGX prefiltered cubemap mip chain, split-sum DFG LUT with roughness and NdotV input, Fresnel energy handling; correct color space and per-pixel view vector.
- Sky light ambient/diffuse response with occlusion, exposure integration, low-light sunset/night behavior. Avoid a flat ambient RGB constant and delete analytic reflection-card hacks only when real IBL path is verified.
- Distinguish distant/infinite sky from local reflection probes; local volume/box projected probes deferred/optional after v1 baseline.
- Tests: chrome rough vs smooth spheres, rotation of HDRI moves reflections, roughness mip continuity, reference energy/BRDF comparisons, no skybox reflection pop.
**Exit:** metal and roughness look materially different without placing artificial specular lights. Reflections correspond to the visible environment.

## 8. BH-060 — real shadows

- `ShadowAtlas` + depth-only caster path for scene geometry with correct face culling, alpha-test policy, two-sided options.
- Sun: start 1 stable orthographic shadow map, then add camera-fitted cascaded shadow maps (e.g., 3–4 cascades), texel snapping/stable projection, practical split scheme, blend near cascade boundaries.
- PCF 3x3/5x5 and selectable bias (constant, slope, normal), receiver-plane/depth precision safeguards, acne/peter-panning tests, adjustable filter radius from sun angular diameter. Investigate EVSM/PCSS for later quality tiers only when baseline stable.
- Point: cubemap shadow maps with bounded shadow-casting lights; spot: perspective depth map; atlas allocation, caching updates, toggle and light range.
- Shadow graph transitions, depth compare descriptors, GPU culling caster reuse and Black-Mesh coverage defined in BH-100.
- Tests: contact shadow and moving-object occluder, sun low-angle and cascade motion stability, no shadow beyond bounds, alpha test, nonuniform transforms, D3D12/Vulkan comparison.
**Exit:** spheres/pedestals cast actual moving shadows on the platform and one another; local lights can cast bounded shadows.

## 9. BH-070 — production PBR materials and texture workflow

- `MaterialAsset` + `MaterialInstance` with base color, metallic, roughness, emissive, normal maps, AO, alpha mode, double-sided flag; optional coat later.
- Tangents, bitangent handedness, normal map tangent-space transforms and normal-space continuity across UV seams and nonuniform scales.
- Texture sampling: mipmaps, filtering/aniso if supported, sRGB for albedo, linear for MR/normal/AO, texture residency and fallbacks, normal renormalization.
- Preserve 24-byte legacy mesh ABI until opt-in stream contract covers normals/tangents/UVs; backwards compatible material defaults.
- Instanced material data and Black-Mesh material-id mapping via stable interface; avoid shader variants explosion.
- Tests: sphere-grid images, normal-map orientation, metallic dielectric F0, roughness floor, tangent seam and mip transitions, material editor save/load.
**Exit:** real authored textured assets shade consistently across API and geometry submission paths.

## 10. BH-080 — atmospheric depth and ambient occlusion

- GTAO or well-tested SSAO with depth/normal reconstruction, radius and horizon sampling, temporal denoising where feasible; AO affects indirect diffuse/specular occlusion, **not direct sun visibility**.
- Integrate aerial perspective with lit scene color by transmittance/in-scattering, apply once and avoid double fogging sky.
- Optional simple exponential height fog for local mood; do not confuse it with atmospheric scattering volume.
- Tests: contact depth cues, AO leaks/disocclusion, camera motion stability, long-range mountains fading correctly, sky edge artifacts.
**Exit:** objects visually connect to surfaces even under diffuse sky and distant geometry fades coherently.

## 11. BH-090 — indirect illumination (v1 bounded GI)

**Chosen v1 floor:** stable irradiance probe/lightmap style indirect-light contribution with skylight and emissive/static bounce where baked or authored; dynamic probe updates optional/limited quality tier. **Do not call this Lumen-class fully dynamic GI.**
- Data format for probe grid or irradiance volumes (SH L1/L2 irradiance, visibility/occlusion, interpolation); static/precomputed transport for static geometry first.
- Probe lighting combines with direct shadows, skylight, AO, exposure and PBR energy, without obvious double counting. Optionally integrate a finite-radius GPU probe update for slow-changing environments as an enhancement.
- If implementing truly dynamic indirect bounce within v1: bounded DDGI-like probes with screen/voxel/traced data *only after* ray-query/tracing acceleration strategy is proven; otherwise label static GI explicitly. Provide no-GI fallback.
- Tests: red-wall color bleed, shadowed interior, moving sun relight behavior documented (static/dynamic), light leaking near thin walls, probe interpolation, probe cache invalidation.
**Exit:** indirect illumination is present, controlled and measured, with clear static/dynamic limits. Fully dynamic multi-bounce GI is a separate roadmap.

## 12. BH-100 — Black-Mesh + renderer unification

- Canonical shader inputs regardless of classic or Black-Mesh path: world position, world normal, tangent/UV when present, material identifier, transforms, skinning where relevant.
- Black-Mesh v1 page/cluster metadata carries or references normalized normal/tangent/UV/material sidecars without breaking residency contracts. Preserve existing LOD/simplifier page identities and no hostile edits to old clusters.
- Shadow caster submission shares Black-Mesh visibility/LOD policy appropriately (light-frustum culling distinct from camera culling), with page fallback for missing shadow LODs and conservative coverage.
- Instanced, indirect and GPU-driven lit submission without CPU per-draw stalls; measure overhead. Keep unlit path and low-tier fallback.
- Tests: side-by-side same object classic vs virtualized, identical material/shadow/IBL, stream-in/out correctness, LOD seam normal consistency, residency-budget stress, all previous Black-Mesh benchmark suites.
**Exit:** neither lighting nor shadow correctness depends on choosing classic vs Black-Mesh.

## 13. BH-110 — authoring, time of day and editor/debug experience

- Light/environment components and material asset inspector, scene persistence, presets (clear noon, golden hour, cloudy day, night, indoor HDRI studio), hot reload/reset.
- Editable sun elevation/azimuth; sky radiance, skylight/IBL, sunlight color and shadows update together. Day/night coherent. Optional astronomical time/location later, not necessary for v1.
- Preview toggles: sun, sky, IBL, shadow, AO, GI. Visualize normals, roughness/metallic, direct/indirect, shadow cascade splits, LUTs, probe placements, overdraw and GPU timings.
- Visual baseline gallery saved with source version, adapter/backend, resolution, exposure, performance. Captures run in deterministic camera poses.
**Exit:** user can create, save and change environment and materials without changing source code or environment variables.

## 14. BH-120 — optimization, verification, v1 release

- Full Debug/Release builds and all enabled CTest suites, D3D12/Vulkan feature and image parity, validation layers where available, no outstanding shader compile warnings, no resource lifetime regressions.
- Automation renders test gallery for noon/sunset/night, indoor, reflective sphere grid, moving shadow casters, one dynamic-light scene, and classic vs Black-Mesh equivalent scene.
- Profiling: RHI per-pass GPU timestamps, CPU update cost, frame graph resource/alias residency, shadow draw cost, sky LUT update cost, material bind overhead, stutter on camera move or environment edit.
- Provisional budgets (not guarantees): 1080p, RTX 4060 Laptop baseline, 60 FPS target for reference scene (<=16.7ms GPU+CPU frame budget); sky LUT amortized/cached; shadow, AO, IBL pass costs measured separately. 1440p quality tier and 4K scalability tested, no promise of identical FPS at 3200x1859.
- No visual hacks necessary for canonical materials; all features have toggles and graceful low-tier fallback; proper README, documented known limitations and release candidate checklist.
- Repeat full regression after *every* stage before moving on; do not rely solely on focused shader tests.
**Exit:** complete v1 acceptance checklist in section 16 passes on both target APIs.

## 15. Dependency chain and gates

```mermaid
flowchart TD
  A[BH-010 RHI & Frame Graph] --> B[BH-020 HDR & camera shading]
  B --> C[BH-030 Scene lights]
  B --> D[BH-040 Sky atmosphere]
  D --> E[BH-050 Skylight & IBL]
  C --> F[BH-060 Shadows]
  B --> G[BH-070 PBR material assets]
  E --> H[BH-080 AO & aerial perspective]
  F --> H
  G --> H
  H --> I[BH-090 Bounded GI]
  F --> J[BH-100 Black-Mesh integration]
  G --> J
  I --> J
  J --> K[BH-110 Editing & time-of-day]
  K --> L[BH-120 Release verification]
```

Parallelization allowed: begin shader authoring contracts and artistic scene work while RHI is built, but no pass may bypass missing capability verification.

**Suggested visible checkpoints:**
- **First accurate sun:** BH-020 + BH-030 (sun light and HDR).
- **First real outdoor sky:** BH-040 + BH-050, coherent skylight and IBL (large visual improvement).
- **First believable grounded scene:** BH-060 and BH-080 (shadows/AO).
- **First asset-authoring-ready PBR scene:** BH-070.
- **First indirect-lit scene:** BH-090.
- **Production-ready geometry parity:** BH-100.
- **Usable engine system:** BH-110 and BH-120.

## 16. Black-Horizon v1 definition of done

- [ ] User can add/disable/rotate sun and local lights in a saved scene.
- [ ] Sky changes smoothly through dawn/day/dusk/night; sun disk aligned with lighting.
- [ ] Skylight illuminates shaded surfaces with actual environment information.
- [ ] Metal and rough materials reflect correctly filtered sky/HDRI; no fake studio cards required.
- [ ] Multiple lights work with documented falloff; spot/point shadows operate.
- [ ] Sun cascaded shadows remain stable as camera moves; correct across nonuniform transforms.
- [ ] PBR textures and tangent-space normals work on authored models.
- [ ] HDR/exposure/tone map yields stable nonclipped display output.
- [ ] AO and aerial perspective are integrated correctly and can be disabled.
- [ ] Bounded probe/lightmap GI gives convincing indirect response; static/dynamic caveats documented.
- [ ] Same reference asset renders correctly through classic and Black-Mesh v1 pathways, including LOD and streaming transitions.
- [ ] Scene light/material/sky settings save/load and are controllable without editing code.
- [ ] D3D12/Vulkan Debug and Release tests plus visual golden-image suites pass.
- [ ] On the reference RTX 4060 Laptop, performance is measured and documented, with a 1080p/60 target quality setting where feasible.
- [ ] Unsupported graphics backends provide explicit feature flags and a stable fallback without crashing.
- [ ] No regression to Black-Mesh tests, residency, culling, or visual correctness.

## 17. Main engineering risks and mitigations

| Risk | Mitigation |
|---|---|
| Current 208-byte Vulkan push constants not portable | Introduce graphics descriptor-backed light/material data in BH-010, retire growing push-constant ABI |
| Sky looks correct but cannot light objects | Require skylight convolution and IBL in BH-050; atmosphere alone not acceptance |
| Shadows flicker, swim, acne or Peter-Panning | Stabilized cascades/texel snapping, bias regression gallery and camera-movement tests |
| Black-Mesh pages lack normals/UVs | Sidecar/cluster attribute schema, stream fallback, stable material IDs, equality tests before replacing old path |
| Material looks artificial despite GGX | Per-pixel view, environment IBL, exposure and energy conservation before aesthetic tuning |
| GI research explodes into Lumen clone | Ship bounded probe/lightmap GI and clearly document future dynamic GI research |
| Color-space errors and double tone mapping | Scene-referred HDR contract, explicit conversions and reference swatches |
| Sky LUT recomputed too often | Dependency-based invalidation, cached transmittance/multi-scattering, only update changed LUTs |
| Low tier devices cannot host full BH | Capability registry, predictable reduced rendering path, never silently use mismatched shader mode |
| Benchmarks look good only in static scene | Animated camera/lights + streaming stress + GPU timestamp/frametime traces |

## 18. Research references

1. Epic Games, *Environmental Light with Fog, Clouds, Sky and Atmosphere*:
   https://dev.epicgames.com/documentation/unreal-engine/environmental-light-with-fog-clouds-sky-and-atmosphere-in-unreal-engine
2. Epic, *Sky Atmosphere Component*:
   https://dev.epicgames.com/documentation/unreal-engine/sky-atmosphere-component-in-unreal-engine
3. Epic, *Sky Lights*:
   https://dev.epicgames.com/documentation/unreal-engine/sky-lights-in-unreal-engine
4. Epic, *Directional Lights*:
   https://dev.epicgames.com/documentation/unreal-engine/directional-lights-in-unreal-engine
5. Sébastien Hillaire, *A Scalable and Production Ready Sky and Atmosphere Rendering Technique* (EGSR 2020):
   https://diglib.eg.org/items/8a3e5350-18b3-46bd-9274-3add5af88c75
6. Eric Bruneton, *Precomputed Atmospheric Scattering — a New Implementation* (2017):
   https://ebruneton.github.io/precomputed_atmospheric_scattering/
7. Brian Karis, *Real Shading in Unreal Engine 4* (SIGGRAPH 2013):
   https://cgvr.cs.uni-bremen.de/teaching/cg_literatur/Brian%20Karis%20-%20Real%20Shading%20in%20Unreal%20Engine%204%2C%202013%20Siggraph%20Course.pdf
8. Microsoft, *Cascaded Shadow Maps*:
   https://learn.microsoft.com/en-us/windows/desktop/DxTechArts/cascaded-shadow-maps
9. Epic, *Lumen Global Illumination and Reflections*: reference for **future** work, explicitly *not* a v1 commitment:
   https://dev.epicgames.com/documentation/unreal-engine/lumen-global-illumination-and-reflections-in-unreal-engine

## 19. First executable next work package — BH-010A

- Audit `rhi_types.h`, `rhi_device.h`, `rhi_d3d12.cpp`, `rhi_vulkan.cpp`, the FrameGraph executor and render pass scheduling.
- Implement just one new sampled graphics texture binding and sampler across D3D12/Vulkan, with a dedicated lit-material shader whose pixel changes when an input texture changes. Avoid a speculative generalized abstraction unsupported by a consumer.
- Add a sample HDR texture target and a GPU readback/transition test, then expand to 2D arrays and cubemaps after this narrow interface passes.
- Preserve old 64-byte transform and all default renderer behavior, ensure full Debug/Release CI.
- Only then start BH-020 and BH-030.

**End of roadmap.**

**2026-11-23 H3.5B.1 progress (not final aerial perspective):** Integrated 1000-m reference local atmosphere optical coefficients and single Sun in-scattering into the classic GGX preview under an opt-in scene-world metres scale. Bounded CPU finite-segment reference uses physical extinction and transmittance. Fixed D3D12 vs Vulkan reciprocal clip-depth mismatch and synchronized canonical GLSL with Vulkan SPIR-V generated header; new CTest `renderer_horizon_h35b_aerial_preview` passes D3D12/Vulkan 4/25-unit near/far capture. This proves correct monotonic first-slice distance response, **not** final froxel volume, full RGB per-pixel integration or textured PBR materials. See [BLACK_HORIZON_H3_5B.md](BLACK_HORIZON_H3_5B.md).

**2026-11-23 H3.6A provisional weather implementation:** Removed the discarded large procedural terrain from interactive Black-Horizon scene. Added first HDR sky-background exponential height fog and lightweight, procedural 10-sample 3D cloud volume on both D3D12 and Vulkan. Backend-neutral fog optical-depth reference; sky shader binds fog/cloud settings through spare atmosphere UBO fields; independent F/C live toggles reuse cached atmosphere LUTs. New CTest and implementation gaps in [BLACK_HORIZON_H3_6_WEATHER.md](BLACK_HORIZON_H3_6_WEATHER.md). All-material/scene-depth fog, true material-driven volumetric clouds, cloud shadows and physical ground are **not** implied.
