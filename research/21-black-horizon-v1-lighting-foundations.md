# Black-Horizon v1 (Horizon One) — Lighting Systems: Research-to-Implementation Map

**Research synthesis:** 2026-11-21
**Source status:** Public technical references rechecked 2026-11-21; engine implementation statements are based on local source, CTest logs and [the current status](../docs/CURRENT_STATUS.md), **not** claims made by the referenced authors.
**Authority:** [Horizon One scope charter](../docs/BLACK_HORIZON_V1_SCOPE_CHARTER.md) and [detailed roadmap](../docs/BLACK_HORIZON_V1_ROADMAP.md).
**Relationship to prior research:** complements [02 (GI)](02-dynamic-gi-sota.md), [07 (materials)](07-materials.md), [08 (reflections/lights)](08-reflections-lights-post.md), [09 (shadows)](09-shadows-terrain.md), [12 (Lumen)](12-lumen-deep.md) and [15 (DDGI)](15-ddgi-culling.md). Those dated studies retain their original statements; this document does not retroactively verify all of their historical claims.

## Research question

What is the least fragile implementation sequence that yields a compelling outdoor **and** indoor real-time lighting system, works on D3D12/Vulkan, and shares materials/shadows with Black-Mesh v1—without silently committing to a Lumen/VSM clone?

**Decision:** Implement *coherent environment lighting*, not an aesthetic skybox. The visible sky, directional sun, skylight irradiance, specular reflection environment, shadows, color-managed HDR, materials and bounded GI must share scene inputs and agree in space/time. Scalable quality tiers matter, but the development RTX 4060 Laptop is **not** an architectural ceiling.

## 1. Primary references and what we can legitimately infer

| Reference | Established technique/behavior | Appropriate Black-Horizon use | Not implied |
| --- | --- | --- | --- |
| Sébastien Hillaire, EGSR 2020, *A Scalable and Production Ready Sky and Atmosphere Rendering Technique* | LUT-assisted procedural sky and aerial perspective with physically based scattering approximations | Atmosphere LUT scheme, sky view and transmittance, sunset response, invalidation policy | That our renderer already implements the paper |
| Eric Bruneton, *Precomputed Atmospheric Scattering — a New Implementation* | Well documented physically based atmospheric scattering implementation and tests | Independent mathematical cross-check for scattering/units and numerical edge cases | License-free source-code copying |
| Epic, *Environmental Light with Fog, Clouds, Sky and Atmosphere* / *Sky Atmosphere* / *Sky Lights* | Directional sun, atmosphere, skylight and clouds form an integrated environment setup | Cohesive sky/sun/skylight design, time-of-day and visible sun disk | Need for all Unreal-specific features or engine internals |
| Google, *Filament: Physically Based Rendering* | GGX/metallic-roughness, diffuse irradiance, roughness-filtered specular IBL and split-sum approximations | Material unit and BRDF conventions, IBL test references, high-quality baseline | Guaranteed 1:1 visual parity |
| Khronos, glTF 2.0 metallic-roughness materials | Well-defined PBR texture channels, color spaces and factors | Importer/material asset compatibility and cross-engine reference assets | Complete glTF loader in present source tree |
| Microsoft, *Cascaded Shadow Maps* | Stable directional shadow cascades and filtering trade-offs | High-quality scalable sun shadows; debug splits and texel snapping | Unreal Virtual Shadow Maps or ray-tracing dependency |
| Microsoft, *Advanced Use of Descriptor Tables* | Application must preserve descriptor versions used by in-flight GPU commands | Descriptor lifetime rationale, immutable GPU snapshots across multiple draws | Current H0 supports arbitrary numbers of simultaneous textures |
| Khronos Vulkan spec, *Descriptor Sets* | Pipeline layout declares descriptor sets and binding indices | Cross-API logical resources mapped to set/binding descriptors | A runtime GLSL compiler, or universal device support |
| Unity, *Adaptive Probe Volumes* (light-probe design) | Probe-based indirect lighting can serve indoor/static scenes and dynamic objects | Bounded v1 GI acceptance: bounced-color test, visibility, probe interpolation | Lumen-equivalent fully dynamic scene GI |
| NVIDIA RTXGI / DDGI paper and project | Dynamic probes use ray-based data and visibility handling | Longer-term dynamic GI exploration and leak-mitigation study | GPU ray-tracing implementation in H0 |

## 2. Architecture dependency: resource contract before the sky

A texture is **not** just a pretty background: atmosphere requires look-up textures; skylight needs sampleable radiance and filtered mip/cubemap data; shadows need sampleable depth; all need explicit sampler, shader, state transition, and lifetime contracts.

As of this checkpoint, verified on native D3D12 and Vulkan:

- **H0.1A**: D3D12 sampled RGBA8 2D graphics texture with red/green GPU pixel verification.
- **H0.1B**: Vulkan combined image sampler, per-draw descriptor snapshots and in-flight retirement; red/green GPU parity.
- **H0.1C.1**: D3D12 frame-slot shader-visible 1,024-entry descriptor pages; verified 1,040-bind rollover and correct two-draw pixels.
- **H0.1C.2**: Versioned graphics resource layout; logical `binding=3` maps to D3D12 `t3/s3` and Vulkan `set 0 / binding 3`; both GPU readbacks `(20,217,33)`. Invalid/unsupported layouts refuse.
- Full Debug/Release builds and **57 of 57 enabled CTest cases passed** per config (58 registered; one iGPU Vulkan test disabled).

**Do not infer** from this infrastructure that HDR render targets, float filtering, cube maps, shadow samplers, multiple textures per draw, light UBOs or sky pass exist. Those are next milestones.

## 3. Sky / sun / atmosphere research decisions

**Chosen foundation:** Hillaire-inspired 2D transmittance LUT, multi-scattering approximation, sky-view LUT and optionally aerial perspective volume, integrated with the same authorable SunLight driving direct illumination and sun shadow maps. The visible disk has angular diameter and transmittance. Rayleigh/Mie scattering and ozone extinction must be parameterized in physically consistent units and tested across noon, sunset and horizon.

**Reject as final solution:** a single static RGB skydome with an unrelated ambient light constant. **Keep as asset option:** HDRI/cubemap backgrounds and fallback for indoor/environment looks.

**Test gate:** animate sun elevation; compare sky disk position, direct sun color/irradiance, sampled skylight radiance, shadows and exposure in one captured scene. No sudden disjoint coloration or numerical blow-up near horizon.

## 4. Sky-derived diffuse and specular environment lighting

Diffuse environment term: integrated sky irradiance, possibly represented as SH/irradiance cubemap. Specular environment term: view-dependent reflection vector + GGX-prefiltered cube mip chain and DFG/split-sum LUT. Correct roughness convention and linear/HDR exposure applied *once*.

**Reject as final solution:** current preview's fixed ambient RGB and analytical white reflection-card hotspots. Those are diagnostic placeholders, not physical environment integration.

**Test gate:** move the sun or rotate HDRI; metal reflections and diffuse shading change with the environment; smooth and rough materials differ predictably. Indoor probe volumes should have priority only where appropriate.

## 5. Shadows: conventional first, modern upgrades later

v1: directional cascaded shadow maps with stable splits, texel snapping, PCF and bias controls; bounded point/spot maps. Depth texture read + comparison sampler capability comes before cascades. Black-Mesh resident geometry submits shadow casters through an explicit interface; camera culling alone is insufficient for light-frustum casters.

Alternative: UE virtual shadow maps offer superior huge-scene flexibility but require a page-cache, per-light allocation and advanced synchronization. They are *not* v1 requirements.

**Test gate:** sun movement, camera rotation, cascade boundary movement, contact quality, no acne/peter-panning beyond documented tolerances, classic-vs-Black-Mesh parity.

## 6. Indirect lighting: meaningful v1, restrained promise

**Chosen:** baked/precomputed probe field or irradiance volume, visibility checks, interpolation and dynamic-object sampling for bounded scenes. Record scene bake state and invalidation on changed static geometry; distinguish dynamic direct sunlight from stale static bounce data.

**Research beyond v1:** bounded dynamic probe updates, DDGI-like rays, ReSTIR and Lumen-like surface cache. No assertion that ray-tracing acceleration structures are already available.

**Test gate:** red-wall diffuse color bleed in an interior, measurable indirect-vs-direct toggles, light leakage tolerance, no fake flat ambient substitute.

## 7. HDR/color management before artistic tuning

Linear scene-referred light accumulation, normalized world and tangent-space normals, physically coherent BRDF parameters, exposure compensation, a documented tone mapper, and one sRGB display conversion are mandatory. HDR format/capability matrix must be tested on **both** APIs, not assumed from enumerations. Auto exposure follows manual exposure validation.

**Test gate:** known floating-point radiance pixel readback; no unexplained clipping, gamma double-conversion, NaNs, or arbitrary shader multipliers.

## 8. Release demonstration matrix

| Scene | Tests | What failure looks like |
| --- | --- | --- |
| Exterior landscape, noon/sunset/night | Sun, atmospheric sky, indirect sky contribution, shadows | Beautiful background but dead objects |
| Material sphere/HDRI laboratory | Glossy/rough metallics, dielectric F0, camera-vector correctness | Fake static reflection cards |
| Indoor probe gallery / Cornell | Local lights, bounded bounced GI, reflections, AO | Colored ambient constant instead of bounce |
| Black-Mesh large multi-resolution scene | Virtualized materials, light-frustum shadow casters, residency/LOD | Unlit streamed geometry or missing shadow pieces |
| Frame-graph/descriptor GPU test | Multiple textures, light UBO, HDR/cubemap/depth sampling | Correct one draw, corrupted second draw or stale descriptor |

## 9. Risks and unresolved measurements

- The D3D12 graphics sampler currently uses static sampler and per-slot SRV snapshots; generalized multi-resource layout, root-signature budget and heap residency remain open.
- The Vulkan descriptor model currently uses a combined sampler and pipeline-owned pools. General binding groups, sampler options and resource-array behavior need new ABI/tests.
- GPU-pixel parity is strong correctness evidence, **not** proof of physically accurate atmospheres or equivalent lighting quality.
- Black-Mesh topology and sidecars remain under their own modular contract: lighting must not overwrite page residency, hierarchy identities or LOD rules.
- Sun/sky/IBL/shadow/GI performance budgets are not measured because those passes are not yet implemented. Preserve hardware-agnostic ambition with explicit quality tiers.
- Before moving to v1 "complete": repeat full Debug/Release and GPU tests plus captured image review, not solely a pretty static screenshot.

## 10. Source links (verified 2026-11-21)

- Hillaire 2020: https://diglib.eg.org/items/8a3e5350-18b3-46bd-9274-3add5af88c75
- Bruneton: https://ebruneton.github.io/precomputed_atmospheric_scattering/
- Epic environment: https://dev.epicgames.com/documentation/unreal-engine/environmental-light-with-fog-clouds-sky-and-atmosphere-in-unreal-engine
- Epic atmosphere: https://dev.epicgames.com/documentation/unreal-engine/sky-atmosphere-component-in-unreal-engine
- Epic Sky Light: https://dev.epicgames.com/documentation/unreal-engine/sky-lights-in-unreal-engine
- Filament PBR: https://google.github.io/filament/Filament.md
- Khronos glTF materials: https://www.khronos.org/gltf/pbr
- Cascaded shadow maps: https://learn.microsoft.com/en-us/windows/desktop/DxTechArts/cascaded-shadow-maps
- D3D12 descriptors: https://learn.microsoft.com/en-us/windows/win32/direct3d12/advanced-use-of-descriptor-tables
- Vulkan descriptors: https://docs.vulkan.org/spec/latest/chapters/descriptorsets.html
- Unity probe volumes: https://docs.unity.com/en-us/engine/6000.3/manual/lighting-overview/lighting/probevolumes/concept
- NVIDIA RTXGI: https://github.com/NVIDIAGameWorks/RTXGI-DDGI

**Revision discipline:** if the actual engine status changes, update [CURRENT_STATUS.md](../docs/CURRENT_STATUS.md), the authoritative [scope charter](../docs/BLACK_HORIZON_V1_SCOPE_CHARTER.md), and the next-task pointer, rather than silently rewriting this dated evidence synthesis.
