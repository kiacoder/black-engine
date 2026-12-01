# Black-Horizon v1 (Horizon One) — Lighting Systems: Research-to-Implementation Map

## Current reconciliation — 2026-11-29

Current native implementation includes depth-aware fog, planetary clouds, clustered lights and persistent virtualized shadow pages. Authored hemisphere diffuse and analytic specular are approximations, not physical sky IBL or GI. [Current status](../docs/CURRENT_STATUS.md) · [Empirical findings](22-project-horizon-empirical-findings.md). Original external-source synthesis remains dated.

---

## Historical material (retained; not current status)

**2026-11-23 implementation checkpoint:** see [REPOSITORY_CHECKPOINT_2026-11-23.md](../docs/REPOSITORY_CHECKPOINT_2026-11-23.md) for the exact H3.4 pushed state and next Renderer/FrameGraph atmosphere-integration task.

**Research synthesis:** 2026-11-21
**Source status:** Public technical references rechecked 2026-11-21; engine implementation statements are based on local source, CTest logs and [the current status](../docs/CURRENT_STATUS.md), **not** claims made by the referenced authors.
**Authority:** [Horizon One scope charter](../docs/BLACK_HORIZON_V1_SCOPE_CHARTER.md) and [detailed roadmap](../docs/BLACK_HORIZON_V1_ROADMAP.md).
**Relationship to prior research:** complements [02 (GI)](02-dynamic-gi-sota.md), [07 (materials)](07-materials.md), [08 (reflections/lights)](08-reflections-lights-post.md), [09 (shadows)](09-shadows-terrain.md), [12 (Lumen)](12-lumen-deep.md) and [15 (DDGI)](15-ddgi-culling.md). Those dated studies retain their original statements; this document does not retroactively verify all of their historical claims.

## Research question

What is the least fragile implementation sequence that yields a compelling outdoor **and** indoor real-time lighting system, works on D3D12/Vulkan, and shares materials/shadows with Black-Mesh v1—without silently committing to a Lumen/VSM clone?

**Decision:** Implement *coherent environment lighting*, not an aesthetic skybox. The visible sky, directional sun, skylight irradiance, specular reflection environment, shadows, color-managed HDR, materials and bounded GI must share scene inputs and agree in space/time. Scalable quality tiers matter, but the development RTX 4060 Laptop is **not** an architectural ceiling.

**2026-11-22 implementation update — H3.1-H3.4 accepted:** H1.0G/H2 still owns the authoritative Scene Sun. The standalone atmosphere module provides validated SI-unit Earth-like planet, Rayleigh, Mie and ozone parameters plus independent CPU references. H3.2 renders a **256x64 RGBA16F** transmittance LUT with **0.000477672 max CPU/GPU error**. H3.3 consumes that actual texture in a **32x32 RGBA16F** approximate multiple-scattering pass using 64 sphere directions, 20 samples/ray and the geometric-series `Psi_ms=L2/(1-f_ms)`; five native probes match the CPU `Psi_ms` oracle with **4.25056e-05 max error** on D3D12/Vulkan. Full Debug and Release registries pass **67/67 enabled tests** each (68 registered). The next research-to-code gate is Renderer/FrameGraph atmosphere integration, followed by atmospheric direct-Sun coupling and aerial perspective. This still does **not** imply the visible sky, IBL or shadows are implemented. See [H3 engineering record](../docs/BLACK_HORIZON_H3.md) and [H1.0G](../docs/BLACK_HORIZON_H1_0G.md).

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
- **H0.1C.3 (2026-11-21 progress update)**: two fragment RGBA8 sampled textures (logical slots 3/7) and one 256-byte descriptor-backed light UniformBuffer (slot 5) in a single draw. Native D3D12/Vulkan GPU color readbacks agree: left `(72,166,31)` and right `(177,64,27)`, with 352 additional draws stressing descriptor page growth. See [engineering record](../docs/BLACK_HORIZON_H0_1C_3.md).
- **H0.2A (2026-11-21 progress update)**: native D3D12/Vulkan committed 2D RGBA16_Float GPU targets, shader sampling and raw half-float readback. Shader writes linear radiance `(4.0,1.0,0.25)` beyond normalized display white; raw 16-bit channels read `0x4400/0x3c00/0x3400`, and test Reinhard mapping yields exactly `(204,127,51)` on both APIs. Separate HDR depth target revealed a D3D12 shared-DSV bug; depth descriptors are now texture-owned. This is **HDR resource infrastructure**, not environment IBL or production filmic exposure. See [H0.2A engineering record](../docs/BLACK_HORIZON_H0_2A.md).
- **H0.2B (2026-11-21 progress update):** native D3D12/Vulkan HDR six-face Cube resources with two mips. Every +X,-X,+Y,-Y,+Z,-Z face is rendered as an independent 16-bit floating-point subresource then sampled in a real TextureCube/samplerCube shader. Exact cross-backend GPU pixel parity: red/green/blue/yellow/magenta/cyan map to 204-channel colors; mip1=85,85,85. No HDRI asset importer, GGX convolution, environment BRDF or visible sky is implied. See [H0.2B engineering record](../docs/BLACK_HORIZON_H0_2B.md).
- **H0.2C.1/.2 (2026-11-21 progress update):** native HostVisible staging-buffer -> HDR Cube face/mip GPU copy on D3D12/Vulkan, using 256-byte row alignment and 512-byte offsets; 12 CPU-authored subresources and in-flight source-buffer retirement verified. Backend-neutral `PrepareHdrCubeFromEquirectangular` converts decoded linear RGB32F panoramas into correctly oriented RGBA16F cubemap faces, packed subresource metadata and checked half floats. GPU proof on all faces/mip1 from panorama (4,1,0.25) produces exactly (204,127,51) on both native APIs. Real Radiance HDR file decoding, production scene HDR graph and true IBL remain unimplemented. See [H0.2C engineering record](../docs/BLACK_HORIZON_H0_2C.md).
- **H0.2C.3A (2026-11-21):** implemented a bounded binary Radiance RGBE .hdr file parser with 32-bit_rle_rgbe scanline run/literal packets, uncompressed RGBE, all eight axis/orientation layouts, and cumulative EXPOSURE metadata. Both D3D12/Vulkan GPU suites write a valid binary RGBE fixture to disk, decode the file into RGB32F, prepare a six-face/two-mip RGBA16F Cube, upload all subresources and verify sampled GPU pixels. Unsupported XYZE, custom primaries and old sentinel run encoding fail explicitly. This is **HDR file ingress**, not HDR scene/IBL lighting. See [H0.2C.3A engineering proof](../docs/BLACK_HORIZON_H0_2C_3A.md).
- **H0.2C.3B.1 (2026-11-21):** native Renderer gained an opt-in `BLACK_ENGINE_HDR_SCENE=1` scene path with `RGBA16_Float` render targets in the shared three-slot transient allocator, FrameGraph-controlled `ColorAttachment -> ShaderRead` transitions, and a per-pixel sampled Reinhard tone-map pass into RGBA8 swapchain. Fixed startup exposure is controlled by `BLACK_ENGINE_HDR_EXPOSURE` in [0.01,32]; it is a diagnostic operator, not production color management. Native scene GPU readback at two sizes agrees on D3D12/Vulkan: foreground (204,127,51) and background (23,31,46) with exposure 4. FrameGraph alias planning now differentiates texture dimensions and mip chains. See [H0.2C.3B.1 renderer proof](../docs/BLACK_HORIZON_H0_2C_3B_1.md). Environment Cube and material/light bindings remain separate, as do IBL and atmosphere.
- **H0.2C.3B.2 (2026-11-21):** D3D12/Vulkan now support a single native fragment draw binding one material Texture2D (RGBA8), one HDR environment Cube (RGBA16F), and one real 256-byte light-weight UBO. The new versioned layout validator requires the exact three resource kinds and fragment stages, in any declaration order. Both APIs preserve earlier per-draw immutable descriptor snapshots, including through 352 additional draws crossing D3D12 descriptor pages and Vulkan descriptor pools. The mixed shader samples +X HDR radiance (4,1,0.25), combines it with the material texture using the UBO, and test Reinhard-maps to GPU pixel RGB8 left (172,98,70), right (138,98,114). Ordered and shuffled declarations match byte-for-byte on both backends. This is **binding infrastructure and diagnostic shading**, not IBL/PBR: the next gate is view-dependent textured metallic-roughness shading in a real HDR scene. See [H0.2C.3B.2 mixed-resource proof](../docs/BLACK_HORIZON_H0_2C_3B_2.md).
- **H1.0A (2026-11-21):** Implemented and native GPU-verified a sampled-texture Cook–Torrance GGX *direct-light* material shader. World-space normals come from the existing normal stream/inverse-transpose matrix; metallic, perceptual roughness, light direction/color/intensity and view vector arrive in a validated 256-byte UBO. One material Texture2D and one HDR Cube are bound together; the Cube's optional normal-direction sample is a default-disabled **diagnostic**, not physical diffuse/specular IBL. Shader emits linear RGBA16F scene color; a separate sampled Reinhard tone-map pass produces final test pixels. Seven real CPU-oracle-checked GPU cases pass D3D12/Vulkan with exact backend pixel parity, including changed metallic, roughness, camera view and high-intensity HDR values. This is not yet a mesh-UV/glTF-sRGB/MaterialAsset scene workflow; next gate H1.0B. See [H1.0A implementation and GPU tests](../docs/BLACK_HORIZON_H1_0A.md).
- **H1.0B.1–H1.0B.6 (2026-11-21):** Added optional native slot-3 float2 UV0 without changing MeshVertex ABI; hardware RGBA8_SRGB encode/decode; immutable validated MaterialAssetV1 ownership; explicit HostVisible RGBA8_UNORM/SRGB upload to committed Texture2D; weak-owner texture/256-byte UBO caching; actual classic-HDR per-mesh material submission through Renderer::Render; independent authored Repeat/Clamp U/V sampler modes; and deterministic full Texture2D mip generation/upload. D3D12/Vulkan exact proofs include varying-UV **(129,132,86)**, sRGB MaterialAsset scene **(105,52,44)**, Repeat/Repeat **(96,162,61)** and explicit LOD1 **(17,203,91)**. CPU mip tests prove linear-light sRGB filtering (~188 vs encoded-space 128) and odd-size full-footprint filtering. See [H1.0B record](../docs/BLACK_HORIZON_H1_0B.md).
- **H1.0C.1–H1.0C.3 (2026-11-22):** Added strict first-party GLB static/PBR ingress, bounded first-party embedded PNG decoding, immutable sRGB base-color ownership, packed linear metallic/roughness texture ingestion with glTF G=roughness/B=metallic semantics, independent base/MR Repeat/Clamp sampler state, and a bounded four-resource native PBR layout. The same encoded PNG fixture is deliberately interpreted as sRGB base color and linear MR data to prove color-space ownership is semantic rather than byte-driven. Native Renderer proof deletes the source GLB before drawing and matches the CPU oracle exactly on both D3D12 and Vulkan: imported packed-material center **(1,1,7)**. Existing B.4/B.5 outputs remain **(105,52,44)** and **(96,162,61)**. See [H1.0C record](../docs/BLACK_HORIZON_H1_0C.md).
- Fresh whole-engine Debug and Release acceptance after H3.4: **67/67 enabled passed** in each configuration (68 registered; one deliberately disabled Vulkan-iGPU test). Vulkan HDR-graph and material acceptance run in separate fresh CTest processes, and monolithic CTest now passes. Full-tree MSVC builds use `/FS` to serialize compiler-PDB writes after C1041 collisions were exposed by the complete Debug build.

- **H1.0D.1–H1.0D.3 (2026-11-22):** Added authored glTF FLOAT VEC4 tangent ingress, linear normalTexture ownership, signed normal scale, independent normal sampler metadata, a reflection-correct 96-byte tangent-frame transform, native five-resource tangent-space normal-map shading, and deterministic vector-aware normal-map mip generation/upload. D3D12/Vulkan match the CPU TBN oracle exactly for identity **(22,0,23)** and reflected-X **(0,0,0)**; explicit generated normal LOD1 is **(180,180,231)** on both APIs while C.3 remains **(1,1,7)**. See [H1.0D record](../docs/BLACK_HORIZON_H1_0D.md).
- **H1.0E.1–H1.0E.2 (2026-11-22):** Added core glTF emissiveFactor and embedded sRGB emissiveTexture ownership, stable 256-byte factor packing, bounded five-resource emissive and six-resource normal+emissive native layouts, and real HDR emissive submission after direct lighting. D3D12/Vulkan match CPU/tone-map references for factor-only **(73,127,170)**, textured emissive **(127,0,173)** and normal+emissive **(133,0,175)**. Full Debug/Release builds and monolithic CTest remain **66/66 enabled passed** in each configuration. See [H1.0E record](../docs/BLACK_HORIZON_H1_0E.md).
- **H1.0F.1–H1.0F.4 (2026-11-22):** Added core glTF OPAQUE/MASK/BLEND metadata and coverage, explicit cull/front-face/blend RHI state, glTF CCW and reflected-transform handling, true double-sided back-face normal reversal, sparse raster-policy PSOs, and bounded classic transparent submission. Native MASK reject/keep is **(23,31,46)** / **(1,1,7)**; single-/double-sided reversed winding is **(23,31,46)** / **(0,0,0)**; sorted BLEND is **(47,77,13)** and the depth-write-off probe is **(76,48,13)** versus CPU **(76,49,13)** on both D3D12/Vulkan. Full Debug/Release builds and monolithic CTest remain **66/66 enabled passed** in each configuration. See [H1.0F record](../docs/BLACK_HORIZON_H1_0F.md).

**Do not infer** full production lighting from the accepted classic material and H3.4 atmosphere/sky-background foundation. The Scene Sun is authorable and the native RHI now proves validated transmittance, approximate multiple scattering, sky-view radiance, HDR sky background and a physical visible Sun disk; however, Renderer/FrameGraph does not yet own/schedule that chain, and scene surfaces still lack atmospheric direct-light tinting, aerial perspective and filtered IBL. The temporary environment Cube remains a diagnostic placeholder until H4/BH-050. AO/occlusion and broader glTF coverage remain separate work; AO should modulate the future indirect/ambient term, not direct sunlight.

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
