# Black-Horizon v1 Scope Charter — "Horizon One"

**2026-11-21 checkpoint:** Latest H0 progress and next task are in section 11/12 below; exact build/test evidence and repository scope are summarized in [REPOSITORY_CHECKPOINT_2026-11-21.md](REPOSITORY_CHECKPOINT_2026-11-21.md).

**Decision date:** 2026-11-21
**Decision owner:** Black Engine project direction (user-delegated technical scoping)
**State:** Scope decision / planning document. No new implementation is claimed.
**Related:** [BLACK_HORIZON_V1_ROADMAP.md](BLACK_HORIZON_V1_ROADMAP.md), [BLACK_HORIZON_BH001.md](BLACK_HORIZON_BH001.md), [RHI_CONTRACT.md](RHI_CONTRACT.md), [FRAME_GRAPH_CONTRACT.md](FRAME_GRAPH_CONTRACT.md)

## 1. The v1 promise

**Horizon One is a cohesive, artist-controllable, real-time physically based lighting system for both outdoor and indoor scenes on native D3D12 and Vulkan, including Black-Mesh v1 geometry.** The system must produce a believable sky, believable materials, real shadows and measurable indirect illumination without requiring dedicated ray-tracing hardware.

The visual acceptance bar is not a screenshot of five colored spheres. A person can load both a natural outdoor sunset scene and an indoor scene with visible bounce light, move the camera or lights, and understand how the world is illuminated.

Ambitious but honest: physically motivated approximations, not offline ground-truth rendering. The word "real" means coherent light transport approximations backed by regression tests, not a claim of exact physical simulation.

## 2. Scope decided — required for the v1 release

### A. Renderer foundations
- Versioned descriptor-backed per-frame/view/draw/material/light constants, sampled 2D and cube textures, sampler/comparison sampler, array/depth resources, resource lifetimes and GPU validation. Do not extend current 208-byte push-constant preview ABI. Vulkan 1.2+ core minimum is 128 bytes; Vulkan 1.4 raises it, but the engine must work on earlier native targets.
- Forward+ style opaque shading and a depth prepass if necessary for lights/AO, as the least disruptive evolution of Black Engine's current forward paths. Evaluate complexity with benchmarks; no mandate to add a G-buffer/deferred architecture solely to match Unreal.
- Frame Graph multipass dependencies: shadow depth, sky LUT, environment lighting, scene HDR, AO, exposure, tone map/present. Shader library compilation/reflection tested by both native APIs.
- Frame-buffer HDR and correct color conversions, manual then automatic exposure, tone mapping, camera-correct view vector and world-space normal transforms.

### B. Sun / sky / atmosphere
- One authorable Sun Light with direction, color temperature/intensity, disk angular diameter and shadow casting.
- Atmospheric Rayleigh/Mie/ozone single + approximate multiple scattering with LUTs (Hillaire-inspired); physically motivated sky color, sun disk, time-of-day orientation, aerial perspective/distance haze.
- Background sky and object sunlight derived from **the same** sun. Sunrise, noon, sunset and night states must not diverge visually. At night, a basic secondary Moon Light and star/cubemap background fallback; moon shadows are quality-dependent.
- Optional manually authored HDRI/skybox environment input; **a skybox is not a replacement for atmospheric sky or skylight**.
- A simple artistic cloud-cover layer is welcome if it doesn't delay critical shading; **true 3D ray-marched volumetric clouds are NOT a v1 gate**.

### C. Real environment lighting + reflections
- Sky-derived diffuse irradiance (cubemap or spherical harmonics) and GGX specular IBL with roughness-prefiltered environment cubemap + split-sum BRDF LUT.
- Real environment response on smooth metal vs rough dielectric; directional coherent sky colors; user HDRI import for studio/indoor scenes.
- At least basic static/local reflection-probe support for enclosed scenes, with explicit probe bounds/priority; box projection only if artifact tests justify.
- Remove preview analytic reflection-card trick from production materials once the true IBL path is ready.

### D. Direct lights + shadows
- Configurable sun, point and spot lights with documented intensity/attenuation conventions. Bounded light lists and culling, not unlimited real-time lights.
- Cascaded, stabilized sun shadow maps with PCF filtering, adjustable bias, no swimming/cascade seams within accepted thresholds; sun-angle shadows update dynamically.
- Shadow maps for spot and a bounded number of point lights, and shadow-caster geometry including classic and Black-Mesh.
- Shadow system is not Virtual Shadow Maps. VSM pages, clipmaps and caching may inspire future Black-Horizon 2+, but a reliable CSM implementation is the v1 baseline.

### E. Real materials
- glTF-compatible metallic-roughness baseColor/metallic/roughness factors and textures, emissive, AO, tangent-space normal map, alpha mask/opaque modes, mipmaps, proper sRGB/linear conversion, sampler/filtering and UV+tangent correctness.
- World-space normals and per-pixel view direction. Per-object/instance material binding, stable material IDs, normal-map parity, nonuniform and negative scaling tests.
- Real rough reflections from IBL. Optional clear-coat, anisotropy, transmission and subsurface are **not** v1 blockers.

### F. Grounding and indirect light
- Ambient occlusion: GTAO-quality or validated robust SSAO integrated with indirect light (not counted as direct shadowing), stable enough under camera motion.
- A **bounded, honest GI system**: precomputed irradiance probe field/lightmap-like indirect bounce for static scenes, sampled per pixel where feasible, with visibility/occlusion/leak controls and dynamic object sampling. Supports indoor color bleeding and keeps dynamic direct sunlight separate.
- Optional sky-probe re-lighting/limited real-time updates if performance and correct scene data permit. No hard dependency on DXR or Vulkan RT; dynamic infinite-bounce Lumen-class GI is not required.
- A simple exponential-height fog control plus scattering aerial perspective integration as applicable; full ray-marched volumetric fog is deferred.

### G. Editor, integration, release
- Simple usable authoring surface (light/material/environment settings, save/load, diagnostic overlay, time-of-day controls). Does NOT depend on completing an entire visual node editor first.
- Black-Mesh v1 receives shading inputs and casts/receives shadows with proper resident, streamed, LOD and indirect-draw fallback. No touching Black-Mesh's memory virtualization principles or current page residency rules except via explicit versioned contracts.
- Three visual acceptance scenes: **Open Landscape**, **Interior Cornell/Gallery**, **Mixed Black-Mesh stress world**. Include time-of-day/noon/sunset/night, reflective materials, moving camera/light, normal maps, shadow motion and streaming.
- D3D12/Vulkan parity, Debug/Release regression, GPU readback/oracle tests, deterministic screenshot captures and GPU timings. Quality tiers (Reduced, Balanced, High). Stable low-tier fallback without pretending every feature exists on D3D11/GL/WebGPU.
- Performance design targets for the reference **RTX 4060 Laptop**: 1080p Balanced target 60 FPS, 1080p High target 30 FPS on specified reference scenes. These are targets requiring profiling, not guaranteed current performance; 3200x1859 is a separate heavy workload.

## 3. Explicitly *not* required for v1

- Lumen-style infinite-bounce fully dynamic GI, on-the-fly arbitrary moving-geometry GI without bake, path tracing or hardware RT dependency.
- Nanite-grade virtual shadow-map page cache or ray-traced soft shadows; our virtual-geometry system is modular but not yet ready to inherit VSM's infrastructure complexity.
- Physically simulated full 3D volumetric clouds, weather systems, precipitation/wind, atmospheric cloud shadows and physically exact lunar scattering.
- Character skin/eyes/hair subsurface/transmission, cinematic depth of field and motion blur, caustics, advanced participating-media transport.
- Complete lighting feature parity on every legacy/web backend, open-world scale/streaming of GI probes, and photorealism in every possible imported scene.
- Proving Black-Horizon "better than Unreal" numerically in v1. First ship a coherent, benchmarked, extensible renderer. Later compete on specific dimensions.

## 4. Hard architectural choices

**Primary shading architecture:** forward+ evolution of existing renderer, rather than rewriting as deferred first. Direct reason: the existing RHI/renderer is forward and Black-Mesh has specialized submissions. Add depth/normal data passes where AO or post effects require, without forcing a full G-buffer.

**Sky atmosphere:** Hillaire-inspired LUT approach with physically motivated wavelength-scaled Rayleigh/Mie/absorption controls. Dynamic sky background plus sky irradiance must share the atmosphere/sun parameter source. Ground-to-space support should be designed into coordinate/LUT domains but only become an acceptance gate after correct ground scenes.

**Material model:** GGX PBR, energy-conscious dielectric/metal handling and split-sum filtered IBL, consistent with Khronos glTF and Filament references. Avoid arbitrary aesthetic radiance multipliers that break authoring across scenes.

**Shadows:** stable cascaded sun shadow maps + conventional local shadow maps, not virtual shadow maps in v1.

**Indirect:** precomputed probe-grid GI for v1 with real bounced radiance, interpolation and visibility; supports dynamic objects and indoor scenes. Research dynamic DDGI for v2; RTXGI-style implementations require ray tracing acceleration structures and shader tables that Black Engine does not currently expose. Static probes are not fake GI; their time-variation limitations must be documented.

**Scalability:** two full native targets first (D3D12 and Vulkan). Other APIs continue their proven unlit/reduced fallback. No forced cross-platform feature parity that blocks native lighting progress.

**Maintenance:** small independent systems `black_horizon/atmosphere`, `black_horizon/environment`, `black_horizon/shadows`, `black_horizon/materials`, `black_horizon/indirect`, `black_horizon/scene`, with renderer/RHI as stable integration boundaries. Avoid one giant renderer.cpp accumulation.

## 5. Milestone order and milestone demonstrations

| Gate | Work | Actual demonstration needed |
|---|---|---|
| **H0** | RHI descriptors, shader inputs, HDR/frame graph, shader build pipeline | 2D/cube textures sampled on both D3D12/Vulkan; HDR debug image |
| **H1** | Camera-correct PBR + material textures | metallic/roughness and textured imported models follow camera |
| **H2** | Scene Sun + time-of-day controller | sun moves correctly; material light direction changes |
| **H3** | Atmosphere LUT sky + aerial perspective | noon, sunset, night with matching sun direction and sky radiance |
| **H4** | Sky Light and HDRI IBL | rough and glossy metals reflect the actual sky/HDRI |
| **H5** | Sun shadows + spot/point light shadows | objects cast stable shadow during camera/light moves |
| **H6** | AO + fog + visual temporal stability | contacts and distant silhouettes no longer look detached |
| **H7** | Indoor indirect probe GI | bounced color from a red wall onto a white wall; no severe light leaks |
| **H8** | Black-Mesh material/shadow parity | identical classic-vs-virtual lit appearance through LOD/streaming |
| **H9** | Authoring UI, save/load, demo scenes, profiling | artist changes scene day/night/materials and exports reproducible image |
| **H10** | Regression, tuning, performance and documented quality modes | v1 candidate passes all release gates; known limitations stated |

H0 blocks nearly everything. H2 and H3 can be developed alongside H1 after H0; H4 follows sky and sampled cubemap resources; H5 can run in parallel with H3/H4 once resource binding and depth render passes are ready. H7 waits until stable lighting/IBL and shadowing are defined. H8 should be prepared with interface tests from H0, but full parity should be accepted after materials and shadows stabilize.

**Visible wins:** at H3 the landscape has a real procedural sky; at H4 the previously dead metallic sphere has real environment reflections; at H5 objects finally cast shadows; at H7 an indoor room has actual bounced light. This is how we retain momentum rather than waiting for all ten gates to see a credible improvement.

## 6. Technical gates at each milestone

Each H milestone must include:
1. Short architecture spec and GPU resource/ABI contract; update docs.
2. CPU/reference or shader validation tests; D3D12 and Vulkan GPU pixel readback where relevant.
3. Screenshot of canonical scene plus **blind visual review** before calling the feature visually complete. Avoid hiding failures with analytic reflection cards.
4. Frame timings, memory allocations and resource-state/lifetime checks; fail on unbounded leaks or crashes.
5. Full Debug/Release build and enabled regression tests; preserve Black-Mesh correctness.
6. API capability gating, fallback, and no destructive Git actions. Keep uncommitted work untouched until the project owner chooses a commit boundary.

## 7. Risk register and stop-conditions

- Descriptor expansion and render graph are the actual schedule-critical path; stop inventing specialized push blocks and resolve it first.
- Atmosphere that visually paints the sky but doesn't light materials **fails H4**. A sun that doesn't cast shadows **fails H5**. A metallic object reflecting fake cards but not the actual world **fails H4**. A colored ambient constant without indirect bounce **fails H7**.
- Probe leakage and indoor occlusion are major risks; validate with simple Cornell box first.
- Black-Mesh normals, tangents, material IDs, page fallback and light-frustum visibility must be versioned. No unsafe page format or shader ABI mutations.
- Device limits: Vulkan earlier-version core push minimum 128 bytes (Vulkan 1.4 minimum 256). Use descriptor-backed data regardless of available larger sizes.
- Dynamic sky-luminance variation must respect HDR and exposure; avoid RGB8 clipping and artificially normalized sunlight.
- Frame budget must not be diagnosed from an **idle (on-demand)** title: benchmark with camera/light motion and per-pass GPU timestamps.
- Scope additions need a formal decision: requirement -> visual/business value -> dependency cost -> acceptance test -> move to v1 or v2. Do not silently grow v1.

## 8. Release definition of done: unambiguous demonstrations

The v1 build must be able to:
- Open a scene and change sun azimuth/elevation through noon and sunset; the sky, shadows, sky light and exposure respond together.
- Load a metallic and rough textured glTF asset; its roughness/normal maps and sky reflections are visibly correct.
- Cast moving sun shadows and a spot/point light shadow in an indoor reference scene, without moving-cascade flicker in normal camera motion.
- Render a partly occluded room with visibly nonzero bounced diffuse radiance (probe/baked), without replacing it with a flat ambient term.
- Show a foggy long-range environment with aerial perspective that correctly fades terrain/meshes relative to sky.
- Switch between classic geometry and Black-Mesh geometry on the same model; texture/shadow/normal results remain consistent across LOD and streaming.
- Change all environment and material parameters through an authoring surface; serialize and restore them.
- Pass both API regression/image suites under the versioned quality preset, report frames/CPU/GPU timings, and run a configured 1080p target test scene under profiled performance budgets.
- Keep an opt-out unlit path and explicit downlevel fallback where features are unsupported.

**Horizon One complete** means those experiences, rather than a count of implemented shaders or a single attractive screenshot.

## 9. Research used to set these boundaries

- Epic Sky Atmosphere: https://dev.epicgames.com/documentation/en-us/unreal-engine/sky-atmosphere-component-in-unreal-engine
- Hillaire atmosphere paper (2020): https://doi.org/10.1111/cgf.14050
- Epic Sky Light: https://dev.epicgames.com/documentation/unreal-engine/sky-lights-in-unreal-engine
- Google Filament physically based renderer: https://google.github.io/filament/Filament.md
- Khronos glTF PBR: https://www.khronos.org/gltf/pbr
- Microsoft Cascaded Shadow Maps: https://learn.microsoft.com/en-us/windows/desktop/DxTechArts/cascaded-shadow-maps
- Epic Virtual Shadow Maps (future comparison): https://dev.epicgames.com/documentation/en-us/unreal-engine/virtual-shadow-maps-in-unreal-engine
- Epic Lumen GI (future comparison): https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-global-illumination-and-reflections-in-unreal-engine
- Unity Adaptive Probe Volumes: https://docs.unity.com/en-us/engine/6000.3/manual/lighting-overview/lighting/probevolumes/concept
- NVIDIA RTXGI/DDGI integration guide: https://github.com/NVIDIAGameWorks/RTXGI-DDGI/blob/main/docs/Integration.md
- AMD FidelityFX CACAO ambient occlusion: https://gpuopen.com/fidelityfx-cacao/
- Godot SDFGI caveats: https://docs.godotengine.org/en/4.4/tutorials/3d/global_illumination/using_sdfgi.html
- Khronos Vulkan device limits: https://docs.vulkan.org/spec/latest/chapters/limits.html

## 10. Hardware-agnostic ambition policy (confirmed on THINKCOCO, 2026-11-21)

**Do not cap Black-Horizon feature ambition by the development laptop.** Direct hardware inspection on THINKCOCO identified a Lenovo 21N5 workstation with Intel Core i9-14900HX (24 cores/32 logical processors), about 32 GB system RAM and NVIDIA RTX 4060 Laptop GPU with 8188 MiB reported VRAM (plus Intel integrated graphics), running Windows 11 Enterprise. The machine supports development and meaningful native GPU tests, but **is not the maximum target platform**.

- Design resources and shader architecture to scale from Reduced to Balanced to High/Ultra/cinematic tiers, informed by empirical profiling rather than speculative assumptions about laptop capacity.
- Allow higher-fidelity optional techniques (e.g. hardware ray queries, ray-traced reflections, ray-assisted probe updates, higher resolution shadow maps, more atmosphere samples) as extension points and separate feature gates. **Their absence must not block the accepted v1 baseline.**
- Where an advanced mode requires hardware features not present or not available in a backend, expose capability detection and an explicit reduced path; keep scene authoring and material semantics consistent.
- Performance targets for the development RTX 4060 remain *measurement targets*, not reasons to remove sky atmosphere, environment IBL, full PBR, shadows, or bounded GI. A quality tier may be slower on that laptop and still be a valid implementation when the limitations are clearly labeled and tested.
- Focus first on **correctness, coherence, modularity and a beautiful visual result**. Optimize each system after instrumented GPU timings. Never trade correctness for a frame-rate number that came from an on-demand idle frame counter.
- As GPU hardware improves, Black-Horizon may increase shadow resolution, sky/IBL sample count, GI probe density, and lighting budgets without changing high-level scene assets.
- Explicitly distinguish future research from a v1 promise: high-end dynamic GI and advanced RT are welcome ambitions; they do not silently become v1 release blockers without a scope-charter change.

## 11. H0 execution status (2026-11-21)

- **H0.1A complete:** native D3D12 opt-in RGBA8 sampled graphics texture via actual SRV descriptor table + static sampler; two GPU readback colors verified; full Debug and Release engine regressions 57/57 enabled passed.
- **H0.1B complete:** Vulkan combined image/sampler descriptors with a real graphics pipeline layout, immutable per-draw snapshots, fence-safe resource retirement, descriptor-pool page growth and GPU pixel parity. Native Vulkan red/green pixels exactly match D3D12; same-frame two-texture binding and in-flight retirement are tested. Full Debug/Release regressions: **57/57 enabled passed** each.
- **H0.1C.1 complete:** D3D12 graphics descriptors now use shared, per-command-allocator-slot shader-visible pages (1,024 SRV slots each), immutable snapshots and fence-proven slot reuse. GPU stress tested with 1,040 extra binds spanning a page boundary, correct two-draw pixels, and safe in-flight texture/pipeline retirement. Full Debug and Release engine suites passed **57/57 enabled** each.
- **H0.1C.2 complete:** Versioned, backend-neutral graphics binding layout with an implemented fragment Texture2D at an explicit logical binding. HLSL t3/s3 and Vulkan set 0/binding 3 produced matching GPU pixels (20,217,33); invalid declarations and wrong binds fail closed, and the native pipelines own their binding data. Full Debug/Release regression **57/57 enabled** each.
- **H0.1C.3 next:** Multiple declared resources per draw (at least two textures plus a descriptor-backed frame/light constant block), with per-draw immutable snapshots and GPU tests; then HDR/cubemaps.
- Technical details and acceptance evidence: [BLACK_HORIZON_H0_1A.md](BLACK_HORIZON_H0_1A.md), [BLACK_HORIZON_H0_1B.md](BLACK_HORIZON_H0_1B.md), [BLACK_HORIZON_H0_1C_1.md](BLACK_HORIZON_H0_1C_1.md), and [BLACK_HORIZON_H0_1C_2.md](BLACK_HORIZON_H0_1C_2.md).
- No scene skybox/atmosphere/IBL is rendered yet. Cross-backend sampleable 2D textures are a verified foundation, **not the complete H0 infrastructure**.

## 12. Next task when coding resumes

**H0.1C.3 — Multi-resource graphics snapshots and descriptor-backed constants.** The native RHI now has versioned binding declarations and a verified single sampled Texture2D at arbitrary logical binding. Next implement multiple simultaneously bound textures and one per-frame/light constant buffer on D3D12/Vulkan, enforce complete binding and immutable per-draw descriptor snapshots, and verify with GPU pixel tests. Then H0.2 adds HDR color targets and cubemap sampling for Sun/Sky/IBL. Build/test all native and Black-Mesh suites after each slice.

No async promises, no hidden release schedule, no commit/push/destructive Git operation by virtue of planning.
