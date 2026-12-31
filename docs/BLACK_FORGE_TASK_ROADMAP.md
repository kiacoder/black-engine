# Black Forge - unified development task roadmap

**Owner direction, 2026-12-30:** Black Forge is the feature, research, optimization and qualification task roadmap. **[Bug Towers](PUBLIC_ISSUES.md)** is the separate bug/audit roadmap. Neither replaces the other.

This is the consolidated task inventory, preserving existing identities and evidence. Original documents are retained as detailed references, not erased. Legacy status is not refreshed by consolidation alone.

## Inventory

| Workstream | Rows |
| --- | ---: |
| Master engine development | 746 |
| Asset pipeline and interoperability | 243 |
| Universal platform | 221 |
| Future systems | 140 |
| Linux platform | 64 |
| Black Horizon lighting definition of done | 16 |
| Importer qualification checklist | 17 |
| Asset foundations | 10 |
| Interchange gates | 24 |
| V1 release gates | 4 |
| Horizon milestones | 12 |
| Optimization workstreams | 11 |
| Optimization hypotheses | 8 |
| Audio roadmap | 25 |
| Audio verified milestones | 9 |
| Black-Mesh detailed backlog | 47 |
| Current engineering continuation | 9 |
| Research review queue | 274 |
| Historical follow-up review | 19 |
| **Total registered rows** | **1899** |

Status provenance: legacy-open=1263, verified-source=15, planned=151, gate=61, review=397, partial=12. Research, design gates and implementation work overlap; totals are registry rows, not independent features or a remaining-work estimate.

## Source coverage

- 55 tracked research reports inspected for explicit task/acceptance sections; every report has actionable rows or a source-scoped review packet.
- Source checklist rows, named engineering workstreams, audio milestones, specialized acceptance gates and current engineering continuation are included; archived issue registers, bug towers, wiki mirrors, test-case lists and narrative-only supporting evidence are not counted as separate task checklists.

## Source map

| Source group | Role |
| --- | --- |
| [BLACK_ENGINE_MASTER_ROADMAP.md](BLACK_ENGINE_MASTER_ROADMAP.md), [BLACK_ASSET_PIPELINE_ROADMAP.md](BLACK_ASSET_PIPELINE_ROADMAP.md), [BLACK_ENGINE_UNIVERSAL_ROADMAP.md](BLACK_ENGINE_UNIVERSAL_ROADMAP.md), [BLACK_ENGINE_FUTURE_SYSTEMS_ROADMAP.md](BLACK_ENGINE_FUTURE_SYSTEMS_ROADMAP.md), [BLACK_ENGINE_LINUX_ROADMAP.md](BLACK_ENGINE_LINUX_ROADMAP.md), [BLACK_HORIZON_V1_ROADMAP.md](BLACK_HORIZON_V1_ROADMAP.md), [BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | Original checklists and task identities |
| [BLACK_ENGINE_OPTIMIZATION_ROADMAP.md](BLACK_ENGINE_OPTIMIZATION_ROADMAP.md), [BLACK_ECHO_AUDIO_ROADMAP.md](BLACK_ECHO_AUDIO_ROADMAP.md), [BACKEND_OPEN_TASKS.md](BACKEND_OPEN_TASKS.md), [BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md), [BLACK_ENGINE_V1_RELEASE_GATES.md](BLACK_ENGINE_V1_RELEASE_GATES.md), [NEXT.md](NEXT.md) | Detailed specifications, milestones and qualification |
| [Research library](../research/README.md) | Detailed research evidence; source-linked review queue below |


## Existing canonical task IDs and checklists

### Master engine development

Source: [BLACK_ENGINE_MASTER_ROADMAP.md](BLACK_ENGINE_MASTER_ROADMAP.md).

#### 1. Project Horizon — environment and visual quality (ENV)

- [ ] **ENV-1** **Legacy unchecked; verify status:** [P0] Fix unnatural GI streaks on floors, walls and ceilings
- [ ] **ENV-2** **Legacy unchecked; verify status:** [P0] Audit all furniture and prop collisions
- [ ] **ENV-3** **Legacy unchecked; verify status:** [P1] Improve bedding, pillows, blankets and mattresses
- [ ] **ENV-4** **Legacy unchecked; verify status:** [P1] Add realistic fabric textures and stitching
- [ ] **ENV-5** **Legacy unchecked; verify status:** [P1] Improve chairs, desks, cabinets and equipment models
- [ ] **ENV-6** **Legacy unchecked; verify status:** [P1] Add realistic wear, scratches, dust and fingerprints
- [ ] **ENV-7** **Legacy unchecked; verify status:** [P1] Fix stretched textures and incorrect UV proportions
- [ ] **ENV-8** **Legacy unchecked; verify status:** [P1] Improve indoor plant geometry and leaf shading
- [ ] **ENV-9** **Legacy unchecked; verify status:** [P1] Improve wall and ceiling architectural detail
- [ ] **ENV-10** **Legacy unchecked; verify status:** [P1] Furnish empty rooms and corridors
- [ ] **ENV-11** **Legacy unchecked; verify status:** [P1] Add skirting boards, switches, sockets and cable conduits
- [ ] **ENV-12** **Legacy unchecked; verify status:** [P1] Improve ventilation ducts and ceiling fixtures
- [ ] **ENV-13** **Legacy unchecked; verify status:** [P1] Improve exterior walls, entrances and roofing
- [ ] **ENV-14** **Legacy unchecked; verify status:** [P1] Improve solar panels and electrical infrastructure
- [ ] **ENV-15** **Legacy unchecked; verify status:** [P1] Reduce repetitive ground and mountain textures
- [ ] **ENV-16** **Legacy unchecked; verify status:** [P1] Improve trees, rocks, grass and undergrowth
- [ ] **ENV-17** **Legacy unchecked; verify status:** [P1] Add believable paths and outdoor working areas
- [ ] **ENV-18** **Legacy unchecked; verify status:** [P1] Improve environmental storytelling and personal belongings
- [ ] **ENV-19** **Legacy unchecked; verify status:** [P2] Add operational equipment displays and animations
- [ ] **ENV-20** **Legacy unchecked; verify status:** [P2] Build additional interior and outdoor showcase scenes

#### 2. Black Horizon — global illumination (GI)

- [ ] **GI-1** **Legacy unchecked; verify status:** [P0] Eliminate hard probe-visibility discontinuities
- [ ] **GI-2** **Legacy unchecked; verify status:** [P0] Implement dedicated reduced-resolution GI evaluation
- [ ] **GI-3** **Legacy unchecked; verify status:** [P0] Implement depth and normal-aware GI reconstruction
- [ ] **GI-4** **Legacy unchecked; verify status:** [P0] Profile expensive GI shader stages independently
- [ ] **GI-5** **Legacy unchecked; verify status:** [P1] Implement temporal GI accumulation and history rejection
- [ ] **GI-6** **Legacy unchecked; verify status:** [P1] Improve probe placement near walls and floors
- [ ] **GI-7** **Legacy unchecked; verify status:** [P1] Prevent light leakage through thin geometry
- [ ] **GI-8** **Legacy unchecked; verify status:** [P1] Improve irradiance interpolation and energy conservation
- [ ] **GI-9** **Legacy unchecked; verify status:** [P1] Optimize GI cache memory and fallback traversal
- [ ] **GI-10** **Legacy unchecked; verify status:** [P1] Support moving objects in optimized GI
- [ ] **GI-11** **Legacy unchecked; verify status:** [P1] Support real-time changes to lights
- [ ] **GI-12** **Legacy unchecked; verify status:** [P1] Improve multiple-bounce indirect lighting
- [ ] **GI-13** **Legacy unchecked; verify status:** [P1] Implement scalable GI across larger environments
- [ ] **GI-14** **Legacy unchecked; verify status:** [P2] Investigate surface-cache and radiance-cache architecture
- [ ] **GI-15** **Legacy unchecked; verify status:** [P2] Investigate hardware-accelerated GI ray queries
- [ ] **GI-16** **Legacy unchecked; verify status:** [P2] Implement high-quality path-traced reference mode
- [ ] **GI-17** **Legacy unchecked; verify status:** [P0] Port optimized GI features to D3D12

#### 3. Real-time reflections and transparency (REF)

- [ ] **REF-1** **Legacy unchecked; verify status:** [P0] Move reflections out of expensive full-resolution material shaders
- [ ] **REF-2** **Legacy unchecked; verify status:** [P1] Implement depth-aware reflection reconstruction
- [ ] **REF-3** **Legacy unchecked; verify status:** [P1] Implement roughness-aware reflection filtering
- [ ] **REF-4** **Legacy unchecked; verify status:** [P1] Improve secondary-hit material and texture shading
- [ ] **REF-5** **Legacy unchecked; verify status:** [P1] Support moving geometry in reflections
- [ ] **REF-6** **Legacy unchecked; verify status:** [P1] Implement temporal reflection denoising
- [ ] **REF-7** **Legacy unchecked; verify status:** [P1] Improve glass transmission and Fresnel response
- [ ] **REF-8** **Legacy unchecked; verify status:** [P1] Implement physically plausible refraction
- [ ] **REF-9** **Legacy unchecked; verify status:** [P1] Support transparent surfaces in GI and weather
- [ ] **REF-10** **Legacy unchecked; verify status:** [P1] Fix transparency sorting and coverage policies
- [ ] **REF-11** **Legacy unchecked; verify status:** [P2] Implement screen-space reflection fallback
- [ ] **REF-12** **Legacy unchecked; verify status:** [P2] Investigate hardware ray-traced reflections
- [ ] **REF-13** **Legacy unchecked; verify status:** [P1] Validate reflections and transparency on both native APIs

#### 4. Lighting and virtualized shadows (SHD)

- [ ] **SHD-1** **Legacy unchecked; verify status:** [P0] Reduce advanced soft-shadow GPU cost
- [ ] **SHD-2** **Legacy unchecked; verify status:** [P1] Implement realistic contact-hardening shadows
- [ ] **SHD-3** **Legacy unchecked; verify status:** [P1] Implement screen-space contact shadows
- [ ] **SHD-4** **Legacy unchecked; verify status:** [P1] Fix point-light cubemap seam filtering
- [ ] **SHD-5** **Legacy unchecked; verify status:** [P1] Improve shadow bias and eliminate acne
- [ ] **SHD-6** **Legacy unchecked; verify status:** [P1] Eliminate detached and floating shadows
- [ ] **SHD-7** **Legacy unchecked; verify status:** [P1] Improve virtualized shadow page allocation
- [ ] **SHD-8** **Legacy unchecked; verify status:** [P1] Improve shadow cache invalidation for moving casters
- [ ] **SHD-9** **Legacy unchecked; verify status:** [P1] Optimize shadow draw submission and caster culling
- [ ] **SHD-10** **Legacy unchecked; verify status:** [P1] Improve clustered light assignment
- [ ] **SHD-11** **Legacy unchecked; verify status:** [P1] Support larger numbers of shadow-casting lights
- [ ] **SHD-12** **Legacy unchecked; verify status:** [P1] Improve physical lighting units and exposure calibration
- [ ] **SHD-13** **Legacy unchecked; verify status:** [P2] Implement area lights and realistic fixture emission
- [ ] **SHD-14** **Legacy unchecked; verify status:** [P2] Support IES light profiles

#### 5. Next-generation PBR materials (MAT)

- [ ] **MAT-1** **Legacy unchecked; verify status:** [P1] Calibrate physically based BRDF against reference renders
- [ ] **MAT-2** **Legacy unchecked; verify status:** [P1] Improve dielectric and metallic shading
- [ ] **MAT-3** **Legacy unchecked; verify status:** [P1] Implement physically filtered GGX image-based lighting
- [ ] **MAT-4** **Legacy unchecked; verify status:** [P1] Improve normal-map quality and tangent-space correctness
- [ ] **MAT-5** **Legacy unchecked; verify status:** [P1] Improve texture mipmapping and anisotropic filtering
- [ ] **MAT-6** **Legacy unchecked; verify status:** [P1] Add specular anti-aliasing
- [ ] **MAT-7** **Legacy unchecked; verify status:** [P1] Build reusable realistic material library
- [ ] **MAT-8** **Legacy unchecked; verify status:** [P1] Improve material instance parameters and inheritance
- [ ] **MAT-9** **Legacy unchecked; verify status:** [P1] Implement fabric sheen and microfibers
- [ ] **MAT-10** **Legacy unchecked; verify status:** [P2] Implement clear-coat shading
- [ ] **MAT-11** **Legacy unchecked; verify status:** [P2] Implement anisotropic brushed-metal shading
- [ ] **MAT-12** **Legacy unchecked; verify status:** [P2] Implement subsurface scattering
- [ ] **MAT-13** **Legacy unchecked; verify status:** [P2] Implement parallax and relief mapping
- [ ] **MAT-14** **Legacy unchecked; verify status:** [P2] Implement layered materials, dirt and wetness
- [ ] **MAT-15** **Legacy unchecked; verify status:** [P2] Implement efficient decals

#### 6. Black Mesh — virtualized geometry (BM)

- [ ] **BM-1** **Legacy unchecked; verify status:** [P0] Unify native PBR rendering with streamed Black Mesh geometry
- [ ] **BM-2** **Legacy unchecked; verify status:** [P0] Implement actual streamed LOD selection in Project Horizon
- [ ] **BM-3** **Legacy unchecked; verify status:** [P1] Improve GPU cluster-frontier selection
- [ ] **BM-4** **Legacy unchecked; verify status:** [P1] Improve hierarchical occlusion culling
- [ ] **BM-5** **Legacy unchecked; verify status:** [P1] Optimize cluster sizes and page organization
- [ ] **BM-6** **Legacy unchecked; verify status:** [P1] Reduce CPU draw preparation overhead
- [ ] **BM-7** **Legacy unchecked; verify status:** [P1] Improve page-request prioritization and prefetching
- [ ] **BM-8** **Legacy unchecked; verify status:** [P1] Optimize GPU page-cache memory usage
- [ ] **BM-9** **Legacy unchecked; verify status:** [P1] Improve LOD transitions and eliminate popping
- [ ] **BM-10** **Legacy unchecked; verify status:** [P1] Validate unique high-density photogrammetry geometry
- [ ] **BM-11** **Legacy unchecked; verify status:** [P1] Improve complex topology and seam handling
- [ ] **BM-12** **Legacy unchecked; verify status:** [P1] Support alpha-tested vegetation
- [ ] **BM-13** **Legacy unchecked; verify status:** [P2] Support animated and deformable geometry
- [ ] **BM-14** **Legacy unchecked; verify status:** [P2] Support displacement and adaptive tessellation
- [ ] **BM-15** **Legacy unchecked; verify status:** [P2] Support world-scale geometry streaming
- [ ] **BM-16** **Legacy unchecked; verify status:** [P2] Integrate virtualized geometry with GI and shadows

#### 7. Black Upscale — temporal rendering (BU)

- [ ] **BU-1** **Legacy unchecked; verify status:** [P0] Implement subpixel projection jitter
- [ ] **BU-2** **Legacy unchecked; verify status:** [P0] Correct jitter-sensitive GI, shadow and weather reconstruction
- [ ] **BU-3** **Legacy unchecked; verify status:** [P1] Implement per-object motion vectors
- [ ] **BU-4** **Legacy unchecked; verify status:** [P1] Improve depth-based disocclusion detection
- [ ] **BU-5** **Legacy unchecked; verify status:** [P1] Implement reactive material masks
- [ ] **BU-6** **Legacy unchecked; verify status:** [P1] Reduce temporal ghosting
- [ ] **BU-7** **Legacy unchecked; verify status:** [P1] Reduce foliage and fine-detail shimmering
- [ ] **BU-8** **Legacy unchecked; verify status:** [P1] Complete production TAA
- [ ] **BU-9** **Legacy unchecked; verify status:** [P1] Implement temporal upscaling
- [ ] **BU-10** **Legacy unchecked; verify status:** [P1] Implement dynamic resolution scaling
- [ ] **BU-11** **Legacy unchecked; verify status:** [P2] Improve reconstruction sharpening
- [ ] **BU-12** **Legacy unchecked; verify status:** [P2] Investigate motion-compensated frame generation
- [ ] **BU-13** **Legacy unchecked; verify status:** [P1] Benchmark temporal reconstruction against native resolution

#### 8. Physical atmosphere and sky (ATM)

- [ ] **ATM-1** **Legacy unchecked; verify status:** [P1] Improve atmospheric scattering accuracy
- [ ] **ATM-2** **Legacy unchecked; verify status:** [P1] Improve aerial perspective across all materials
- [ ] **ATM-3** **Legacy unchecked; verify status:** [P1] Optimize atmosphere LUT generation and refresh
- [ ] **ATM-4** **Legacy unchecked; verify status:** [P1] Improve atmosphere cache reuse during camera movement
- [ ] **ATM-5** **Legacy unchecked; verify status:** [P1] Fix ground-to-space visual transitions
- [ ] **ATM-6** **Legacy unchecked; verify status:** [P1] Improve horizon and lower-hemisphere rendering
- [ ] **ATM-7** **Legacy unchecked; verify status:** [P1] Unify atmosphere, clouds and fog transport
- [ ] **ATM-8** **Legacy unchecked; verify status:** [P1] Improve atmospheric Sun and sky irradiance
- [ ] **ATM-9** **Legacy unchecked; verify status:** [P2] Implement physically plausible night sky
- [ ] **ATM-10** **Legacy unchecked; verify status:** [P2] Improve sunrise, sunset and twilight
- [ ] **ATM-11** **Legacy unchecked; verify status:** [P2] Add Moon and star rendering
- [ ] **ATM-12** **Legacy unchecked; verify status:** [P2] Implement planetary atmosphere presets

#### 9. Planetary volumetric clouds (CLOUD)

- [ ] **CLOUD-1** **Legacy unchecked; verify status:** [P0] Optimize dense moving-cloud GPU performance
- [ ] **CLOUD-2** **Legacy unchecked; verify status:** [P0] Fix unexplained Vulkan HDR determinism failures
- [ ] **CLOUD-3** **Legacy unchecked; verify status:** [P1] Implement hierarchical empty-space skipping
- [ ] **CLOUD-4** **Legacy unchecked; verify status:** [P1] Improve adaptive cloud ray marching
- [ ] **CLOUD-5** **Legacy unchecked; verify status:** [P1] Optimize cloud sunlight transport reuse
- [ ] **CLOUD-6** **Legacy unchecked; verify status:** [P1] Improve cloud temporal reconstruction
- [ ] **CLOUD-7** **Legacy unchecked; verify status:** [P1] Improve cloud self-shadowing and multiple scattering
- [ ] **CLOUD-8** **Legacy unchecked; verify status:** [P1] Improve cloud appearance from above and below
- [ ] **CLOUD-9** **Legacy unchecked; verify status:** [P1] Eliminate temporal flickering and cloud-edge artifacts
- [ ] **CLOUD-10** **Legacy unchecked; verify status:** [P1] Implement world-space weather maps
- [ ] **CLOUD-11** **Legacy unchecked; verify status:** [P1] Implement scalable planetary cloud layers
- [ ] **CLOUD-12** **Legacy unchecked; verify status:** [P2] Improve cumulus, stratus and cirrus providers
- [ ] **CLOUD-13** **Legacy unchecked; verify status:** [P2] Implement cloud shadows on terrain and buildings
- [ ] **CLOUD-14** **Legacy unchecked; verify status:** [P2] Implement storm clouds and dynamic weather fronts

#### 10. Fog and volumetric effects (FOG)

- [ ] **FOG-1** **Legacy unchecked; verify status:** [P1] Finish production exponential height fog
- [ ] **FOG-2** **Legacy unchecked; verify status:** [P1] Fix fog blending at geometry and sky boundaries
- [ ] **FOG-3** **Legacy unchecked; verify status:** [P1] Improve local fog volumes
- [ ] **FOG-4** **Legacy unchecked; verify status:** [P1] Implement efficient froxel-based volumetric lighting
- [ ] **FOG-5** **Legacy unchecked; verify status:** [P1] Improve volumetric fog shadows
- [ ] **FOG-6** **Legacy unchecked; verify status:** [P1] Support multiple overlapping fog layers
- [ ] **FOG-7** **Legacy unchecked; verify status:** [P1] Integrate fog with glass and transparent materials
- [ ] **FOG-8** **Legacy unchecked; verify status:** [P2] Implement realistic light shafts
- [ ] **FOG-9** **Legacy unchecked; verify status:** [P2] Implement indoor dust and atmospheric haze
- [ ] **FOG-10** **Legacy unchecked; verify status:** [P2] Implement scalable smoke volumes
- [ ] **FOG-11** **Legacy unchecked; verify status:** [P2] Add fog and cloud quality presets

#### 11. Cinematic post-processing (POST)

- [ ] **POST-1** **Legacy unchecked; verify status:** [P1] Implement proper multiresolution HDR bloom
- [ ] **POST-2** **Legacy unchecked; verify status:** [P1] Implement histogram-based automatic exposure
- [ ] **POST-3** **Legacy unchecked; verify status:** [P1] Improve filmic tone mapping and highlight rolloff
- [ ] **POST-4** **Legacy unchecked; verify status:** [P1] Implement color grading and LUT support
- [ ] **POST-5** **Legacy unchecked; verify status:** [P1] Validate HDR and SDR color-space handling
- [ ] **POST-6** **Legacy unchecked; verify status:** [P2] Implement depth of field
- [ ] **POST-7** **Legacy unchecked; verify status:** [P2] Implement motion blur
- [ ] **POST-8** **Legacy unchecked; verify status:** [P2] Implement physically inspired lens flare
- [ ] **POST-9** **Legacy unchecked; verify status:** [P2] Implement cinematic camera controls
- [ ] **POST-10** **Legacy unchecked; verify status:** [P2] Implement screenshot and cinematic sequence tools

#### 12. Terrain, vegetation and large worlds (WORLD)

- [ ] **WORLD-1** **Legacy unchecked; verify status:** [P1] Improve terrain material blending
- [ ] **WORLD-2** **Legacy unchecked; verify status:** [P1] Implement slope and altitude-aware terrain textures
- [ ] **WORLD-3** **Legacy unchecked; verify status:** [P1] Reduce visible texture tiling
- [ ] **WORLD-4** **Legacy unchecked; verify status:** [P1] Improve vegetation distribution and grounding
- [ ] **WORLD-5** **Legacy unchecked; verify status:** [P1] Implement vegetation instancing and GPU culling
- [ ] **WORLD-6** **Legacy unchecked; verify status:** [P2] Implement vegetation wind animation
- [ ] **WORLD-7** **Legacy unchecked; verify status:** [P2] Implement terrain virtual textures
- [ ] **WORLD-8** **Legacy unchecked; verify status:** [P2] Implement terrain editing and sculpting
- [ ] **WORLD-9** **Legacy unchecked; verify status:** [P2] Implement world partition and streaming
- [ ] **WORLD-10** **Legacy unchecked; verify status:** [P2] Implement large-world coordinate precision
- [ ] **WORLD-11** **Legacy unchecked; verify status:** [P2] Implement planetary terrain LOD
- [ ] **WORLD-12** **Legacy unchecked; verify status:** [P2] Implement biome and ecosystem generation
- [ ] **WORLD-13** **Legacy unchecked; verify status:** [P2] Implement rivers, lakes and oceans
- [ ] **WORLD-14** **Legacy unchecked; verify status:** [P2] Implement water waves, foam and underwater shading
- [ ] **WORLD-15** **Legacy unchecked; verify status:** [P2] Implement snow, rain and wet surfaces

#### 13. Renderer and GPU infrastructure (RHI)

- [ ] **RHI-1** **Legacy unchecked; verify status:** [P0] Implement multiple render targets and G-buffer support
- [ ] **RHI-2** **Legacy unchecked; verify status:** [P0] Expand FrameGraph for dedicated lighting passes
- [ ] **RHI-3** **Legacy unchecked; verify status:** [P0] Fix intermittent D3D12 resource teardown crashes
- [ ] **RHI-4** **Legacy unchecked; verify status:** [P1] Improve descriptor allocation and resource binding
- [ ] **RHI-5** **Legacy unchecked; verify status:** [P1] Replace rigid shader source matching with reflection-based pipelines
- [ ] **RHI-6** **Legacy unchecked; verify status:** [P1] Improve pipeline and shader caching
- [ ] **RHI-7** **Legacy unchecked; verify status:** [P1] Implement efficient transient resource allocation
- [ ] **RHI-8** **Legacy unchecked; verify status:** [P1] Improve GPU buffer and texture memory management
- [ ] **RHI-9** **Legacy unchecked; verify status:** [P1] Optimize barriers, synchronization and resource transitions
- [ ] **RHI-10** **Legacy unchecked; verify status:** [P1] Improve depth prepass and early-Z policy
- [ ] **RHI-11** **Legacy unchecked; verify status:** [P1] Implement multithreaded command recording
- [ ] **RHI-12** **Legacy unchecked; verify status:** [P1] Investigate asynchronous compute scheduling
- [ ] **RHI-13** **Legacy unchecked; verify status:** [P1] Improve bindless and GPU-driven rendering infrastructure
- [ ] **RHI-14** **Legacy unchecked; verify status:** [P1] Improve GPU device-loss recovery
- [ ] **RHI-15** **Legacy unchecked; verify status:** [P2] Implement scalable render quality presets
- [ ] **RHI-16** **Legacy unchecked; verify status:** [P2] Expand hardware ray-tracing RHI support

#### 14. Performance — Road to 120 FPS (PERF)

- [ ] **PERF-1** **Legacy unchecked; verify status:** [P0] Establish repeatable native 1080p performance baseline
- [ ] **PERF-2** **Legacy unchecked; verify status:** [P0] Add individual GPU timing scopes for all expensive passes
- [ ] **PERF-3** **Legacy unchecked; verify status:** [P0] Reduce GI cost toward production frame budget
- [ ] **PERF-4** **Legacy unchecked; verify status:** [P0] Reduce reflection cost toward production frame budget
- [ ] **PERF-5** **Legacy unchecked; verify status:** [P0] Optimize moving dense-cloud workloads
- [ ] **PERF-6** **Legacy unchecked; verify status:** [P1] Reduce frame-time spikes and improve p95/p99 latency
- [ ] **PERF-7** **Legacy unchecked; verify status:** [P1] Optimize CPU scene and render submission
- [ ] **PERF-8** **Legacy unchecked; verify status:** [P1] Reduce VRAM consumption
- [ ] **PERF-9** **Legacy unchecked; verify status:** [P1] Improve thermal efficiency and sustained laptop performance
- [ ] **PERF-10** **Legacy unchecked; verify status:** [P1] Benchmark at 720p, 1080p, 1440p and 4K
- [ ] **PERF-11** **Legacy unchecked; verify status:** [P1] Measure moving-camera rather than stationary-only performance
- [ ] **PERF-12** **Legacy unchecked; verify status:** [P1] Test large scenes containing unique geometry
- [ ] **PERF-13** **Legacy unchecked; verify status:** [P1] Validate sustained native 1080p 120 FPS
- [ ] **PERF-14** **Legacy unchecked; verify status:** [P2] Benchmark fairly against equivalent Unreal Engine scenes
- [ ] **PERF-15** **Legacy unchecked; verify status:** [P2] Optimize for lower-end integrated GPUs

#### 15. Asset pipeline and scene management (ASSET)

- [ ] **ASSET-1** **Legacy unchecked; verify status:** [P1] Expand GLB/glTF primitive and node support
- [ ] **ASSET-2** **Legacy unchecked; verify status:** [P1] Support broader texture formats and compression
- [ ] **ASSET-3** **Legacy unchecked; verify status:** [P1] Improve OBJ/MTL material import
- [ ] **ASSET-4** **Legacy unchecked; verify status:** [P1] Support imported skeletons and animations
- [ ] **ASSET-5** **Legacy unchecked; verify status:** [P1] Implement automatic texture validation
- [ ] **ASSET-6** **Legacy unchecked; verify status:** [P1] Implement automatic UV and geometry defect detection
- [ ] **ASSET-7** **Legacy unchecked; verify status:** [P1] Improve asset dependency tracking
- [ ] **ASSET-8** **Legacy unchecked; verify status:** [P1] Implement asset versioning and stable identifiers
- [ ] **ASSET-9** **Legacy unchecked; verify status:** [P1] Improve scene serialization and migrations
- [ ] **ASSET-10** **Legacy unchecked; verify status:** [P1] Implement asset hot reload
- [ ] **ASSET-11** **Legacy unchecked; verify status:** [P2] Implement reusable prefabs
- [ ] **ASSET-12** **Legacy unchecked; verify status:** [P2] Implement asset cooking and game packaging
- [ ] **ASSET-13** **Legacy unchecked; verify status:** [P2] Implement broader format import, including FBX

#### 16. Black Rupture — physics and destruction (PHYS)

- [ ] **PHYS-1** **Legacy unchecked; verify status:** [P2] Implement runtime collision detection
- [ ] **PHYS-2** **Legacy unchecked; verify status:** [P2] Implement broad-phase spatial acceleration
- [ ] **PHYS-3** **Legacy unchecked; verify status:** [P2] Implement rigid-body dynamics
- [ ] **PHYS-4** **Legacy unchecked; verify status:** [P2] Implement stable contact resolution and friction
- [ ] **PHYS-5** **Legacy unchecked; verify status:** [P2] Implement character controller and stair traversal
- [ ] **PHYS-6** **Legacy unchecked; verify status:** [P2] Implement continuous collision detection
- [ ] **PHYS-7** **Legacy unchecked; verify status:** [P2] Implement joints, constraints and ragdolls
- [ ] **PHYS-8** **Legacy unchecked; verify status:** [P3] Implement stress simulation and fracture
- [ ] **PHYS-9** **Legacy unchecked; verify status:** [P3] Implement destructible environments
- [ ] **PHYS-10** **Legacy unchecked; verify status:** [P3] Implement vehicle physics
- [ ] **PHYS-11** **Legacy unchecked; verify status:** [P3] Investigate cloth and soft-body simulation

#### 17. Black Matter — particles and VFX (FX)

- [ ] **FX-1** **Legacy unchecked; verify status:** [P2] Implement GPU particle simulation
- [ ] **FX-2** **Legacy unchecked; verify status:** [P2] Implement particle emitters and lifetime controls
- [ ] **FX-3** **Legacy unchecked; verify status:** [P2] Implement particle collisions
- [ ] **FX-4** **Legacy unchecked; verify status:** [P2] Implement sparks, dust, smoke and fire effects
- [ ] **FX-5** **Legacy unchecked; verify status:** [P2] Implement particle lighting
- [ ] **FX-6** **Legacy unchecked; verify status:** [P2] Implement particle sorting and transparency
- [ ] **FX-7** **Legacy unchecked; verify status:** [P3] Implement fluid simulation
- [ ] **FX-8** **Legacy unchecked; verify status:** [P3] Implement visual particle graph authoring

#### 18. Gameplay, animation and audio (CORE)

- [ ] **CORE-1** **Legacy unchecked; verify status:** [P2] Improve entity-component system scalability
- [ ] **CORE-2** **Legacy unchecked; verify status:** [P2] Implement hierarchical scene transforms
- [ ] **CORE-3** **Legacy unchecked; verify status:** [P2] Implement input action mapping
- [ ] **CORE-4** **Legacy unchecked; verify status:** [P2] Implement gameplay scripting and API bindings
- [ ] **CORE-5** **Legacy unchecked; verify status:** [P2] Implement skeletal animation runtime
- [ ] **CORE-6** **Legacy unchecked; verify status:** [P2] Implement animation blending and state machines
- [ ] **CORE-7** **Legacy unchecked; verify status:** [P2] Implement inverse kinematics
- [ ] **CORE-8** **Legacy unchecked; verify status:** [P2] Extend Black Echo spatial audio beyond stereo positioning, Doppler and Windows playback. HRTF and additional output platforms remain open.
- [ ] **CORE-9** **Legacy unchecked; verify status:** [P2] Extend environmental acoustics beyond CPU material-box occlusion, first reflections and room reverb. Scene bindings support authored zones. Portals and persistent editor authoring remain open.
- [ ] **CORE-10** **Legacy unchecked; verify status:** [P2] Implement navigation meshes and pathfinding
- [ ] **CORE-11** **Legacy unchecked; verify status:** [P3] Implement multiplayer replication
- [ ] **CORE-12** **Legacy unchecked; verify status:** [P3] Implement deterministic simulation and replay
- [ ] **CORE-13** **Legacy unchecked; verify status:** [P3] Implement UI widgets for game applications

#### 19. Black Studio — visual editor (deferred) (STUDIO)

- [ ] **STUDIO-1** **Legacy unchecked; verify status:** [P2] Implement editor application and viewport
- [ ] **STUDIO-2** **Legacy unchecked; verify status:** [P2] Implement scene hierarchy and object inspector
- [ ] **STUDIO-3** **Legacy unchecked; verify status:** [P2] Implement transform gizmos and snapping
- [ ] **STUDIO-4** **Legacy unchecked; verify status:** [P2] Implement undo and redo
- [ ] **STUDIO-5** **Legacy unchecked; verify status:** [P2] Implement asset browser
- [ ] **STUDIO-6** **Legacy unchecked; verify status:** [P2] Implement drag-and-drop scene authoring
- [ ] **STUDIO-7** **Legacy unchecked; verify status:** [P2] Implement material editing
- [ ] **STUDIO-8** **Legacy unchecked; verify status:** [P2] Implement lighting and weather editing
- [ ] **STUDIO-9** **Legacy unchecked; verify status:** [P2] Implement terrain and foliage editing
- [ ] **STUDIO-10** **Legacy unchecked; verify status:** [P2] Implement editor save/load and autosave
- [ ] **STUDIO-11** **Legacy unchecked; verify status:** [P3] Implement visual material graph
- [ ] **STUDIO-12** **Legacy unchecked; verify status:** [P3] Implement animation timeline
- [ ] **STUDIO-13** **Legacy unchecked; verify status:** [P3] Implement visual gameplay scripting
- [ ] **STUDIO-14** **Legacy unchecked; verify status:** [P3] Implement play-in-editor and game export

#### 20. Black Lab, AI tools and automated testing (LAB)

- [ ] **LAB-1** **Legacy unchecked; verify status:** [P0] Expand automatic screenshot defect detection
- [ ] **LAB-2** **Legacy unchecked; verify status:** [P0] Add reproducible full-scene visual regression suites
- [ ] **LAB-3** **Legacy unchecked; verify status:** [P1] Automate object intersection and support checks
- [ ] **LAB-4** **Legacy unchecked; verify status:** [P1] Automate camera clearance and navigation route checks
- [ ] **LAB-5** **Legacy unchecked; verify status:** [P1] Improve BlackBridge scene inspection and editing tools
- [ ] **LAB-6** **Legacy unchecked; verify status:** [P1] Improve live engine control and diagnostics
- [ ] **LAB-7** **Legacy unchecked; verify status:** [P1] Implement depth, normal, material and object-ID capture
- [ ] **LAB-8** **Legacy unchecked; verify status:** [P1] Implement GPU pixel ancestry diagnostics
- [ ] **LAB-9** **Legacy unchecked; verify status:** [P1] Expand numerical CPU/GPU rendering oracles
- [ ] **LAB-10** **Legacy unchecked; verify status:** [P1] Implement automated performance regression gates
- [ ] **LAB-11** **Legacy unchecked; verify status:** [P1] Implement cross-API image comparison automation
- [ ] **LAB-12** **Legacy unchecked; verify status:** [P1] Improve crash and GPU fault diagnostics
- [ ] **LAB-13** **Legacy unchecked; verify status:** [P2] Implement AI-assisted constrained scene placement

#### 21. Platform support, documentation and release (REL)

- [ ] **REL-1** **Legacy unchecked; verify status:** [P0] Reconcile README and outdated roadmap documents
- [ ] **REL-2** **Legacy unchecked; verify status:** [P0] Audit and organize the 1,023 working-tree status entries
- [ ] **REL-3** **Legacy unchecked; verify status:** [P0] Resolve known intermittent Vulkan and D3D12 failures
- [ ] **REL-4** **Legacy unchecked; verify status:** [P0] Run fresh full Debug and Release regression suites
- [ ] **REL-5** **Legacy unchecked; verify status:** [P1] Complete Vulkan/D3D12 feature parity
- [ ] **REL-6** **Legacy unchecked; verify status:** [P1] Validate legacy Direct3D and OpenGL fallbacks
- [ ] **REL-7** **Legacy unchecked; verify status:** [P1] Audit WebGL and WebGPU compatibility
- [ ] **REL-8** **Legacy unchecked; verify status:** [P1] Expand AMD, Intel and NVIDIA hardware testing
- [ ] **REL-9** **Legacy unchecked; verify status:** [P1] Audit third-party assets and license compliance
- [ ] **REL-10** **Legacy unchecked; verify status:** [P1] Audit resource leaks and importer security
- [ ] **REL-11** **Legacy unchecked; verify status:** [P1] Improve installation and reproducible builds
- [ ] **REL-12** **Legacy unchecked; verify status:** [P1] Write developer API and architecture documentation
- [ ] **REL-13** **Legacy unchecked; verify status:** [P1] Create sample projects and tutorials
- [ ] **REL-14** **Legacy unchecked; verify status:** [P1] Prepare organized reviewable commits and release notes
- [ ] **REL-15** **Legacy unchecked; verify status:** [P1] Establish CI build and test matrix
- [ ] **REL-16** **Legacy unchecked; verify status:** [P2] Choose and apply appropriate open-source licensing
- [ ] **REL-17** **Legacy unchecked; verify status:** [P2] Prepare public repository and release packages
- [ ] **REL-18** **Legacy unchecked; verify status:** [P2] Qualify first public engine release

#### 22. Expanded visual quality and accessibility (VIS)

- [ ] **VIS-1** **Legacy unchecked; verify status:** [P1] Build calibrated material and color reference charts
- [ ] **VIS-2** **Legacy unchecked; verify status:** [P1] Implement automated UV stretch heatmaps and texel-density checks
- [ ] **VIS-3** **Legacy unchecked; verify status:** [P1] Build weathered architectural trim and modular construction kits
- [ ] **VIS-4** **Legacy unchecked; verify status:** [P1] Add believable seams, fasteners, gaskets and maintenance labels
- [ ] **VIS-5** **Legacy unchecked; verify status:** [P1] Validate door swing clearance and furniture access zones
- [ ] **VIS-6** **Legacy unchecked; verify status:** [P1] Fix floating props using support-contact tests
- [ ] **VIS-7** **Legacy unchecked; verify status:** [P1] Add lighting fixture emissive area geometry
- [ ] **VIS-8** **Legacy unchecked; verify status:** [P1] Add exterior drainage, service access and safety railings
- [ ] **VIS-9** **Legacy unchecked; verify status:** [P2] Add procedural aging masks and localized grime
- [ ] **VIS-10** **Legacy unchecked; verify status:** [P2] Build reference lighting scenes for indoor, outdoor and mixed exposure
- [ ] **VIS-11** **Legacy unchecked; verify status:** [P2] Develop scalable real-time vegetation translucency
- [ ] **VIS-12** **Legacy unchecked; verify status:** [P2] Add believable fabric folds and baked wrinkle maps
- [ ] **VIS-13** **Legacy unchecked; verify status:** [P2] Develop hair and fur rendering
- [ ] **VIS-14** **Legacy unchecked; verify status:** [P2] Develop eye, skin and layered character shading
- [ ] **VIS-15** **Legacy unchecked; verify status:** [P2] Add accessibility-safe high-contrast and color-vision UI modes
- [ ] **VIS-16** **Legacy unchecked; verify status:** [P3] Add artist-controlled stylized rendering modes
- [ ] **VIS-17** **Legacy unchecked; verify status:** [P3] Build a cinematic character showcase
- [ ] **VIS-18** **Legacy unchecked; verify status:** [P3] Build a physically calibrated automotive showcase
- [ ] **VIS-19** **Legacy unchecked; verify status:** [P3] Build a dense city showcase
- [ ] **VIS-20** **Legacy unchecked; verify status:** [P3] Build a planetary orbital-to-surface showcase

#### 23. Advanced light transport research (RT)

- [ ] **RT-1** **Legacy unchecked; verify status:** [P2] Compare DDGI, radiance cascades and surfel-based GI on identical scenes
- [ ] **RT-2** **Legacy unchecked; verify status:** [P2] Investigate GPU BVH construction and refitting
- [ ] **RT-3** **Legacy unchecked; verify status:** [P2] Investigate quantized acceleration structures and traversal bandwidth
- [ ] **RT-4** **Legacy unchecked; verify status:** [P2] Research reservoir-based direct-light sampling
- [ ] **RT-5** **Legacy unchecked; verify status:** [P2] Research reservoir-based indirect-light sampling
- [ ] **RT-6** **Legacy unchecked; verify status:** [P2] Implement spatiotemporal variance estimation
- [ ] **RT-7** **Legacy unchecked; verify status:** [P2] Investigate adaptive sampling driven by estimated error
- [ ] **RT-8** **Legacy unchecked; verify status:** [P2] Investigate multiple importance sampling for environment and emissive lights
- [ ] **RT-9** **Legacy unchecked; verify status:** [P2] Develop reference denoiser and separate diffuse/specular history
- [ ] **RT-10** **Legacy unchecked; verify status:** [P2] Benchmark ray query versus software BVH paths
- [ ] **RT-11** **Legacy unchecked; verify status:** [P2] Integrate dynamic emissive geometry lighting
- [ ] **RT-12** **Legacy unchecked; verify status:** [P2] Develop robust probe relocation and classification
- [ ] **RT-13** **Legacy unchecked; verify status:** [P2] Research directional irradiance encoding and compression
- [ ] **RT-14** **Legacy unchecked; verify status:** [P3] Develop offline path tracer with progressive accumulation
- [ ] **RT-15** **Legacy unchecked; verify status:** [P3] Add reference participating-media transport and spectral experiments
- [ ] **RT-16** **Legacy unchecked; verify status:** [P3] Investigate caustics and complex transmission
- [ ] **RT-17** **Legacy unchecked; verify status:** [P3] Investigate neural radiance caching under bounded quality and memory gates
- [ ] **RT-18** **Legacy unchecked; verify status:** [P3] Explore hybrid raster/ray-traced render presets

#### 24. Advanced GPU and rendering research (GPU)

- [ ] **GPU-1** **Legacy unchecked; verify status:** [P1] Add GPU-driven visibility buffer prototype with material resolve
- [ ] **GPU-2** **Legacy unchecked; verify status:** [P1] Evaluate depth pyramid cost and accuracy at odd resolutions
- [ ] **GPU-3** **Legacy unchecked; verify status:** [P1] Add texture residency telemetry and budget enforcement
- [ ] **GPU-4** **Legacy unchecked; verify status:** [P1] Build draw/dispatch validation and GPU-side bounds checks
- [ ] **GPU-5** **Legacy unchecked; verify status:** [P1] Add per-pass shader occupancy and bandwidth profiling workflow
- [ ] **GPU-6** **Legacy unchecked; verify status:** [P1] Investigate frame pacing and swapchain latency
- [ ] **GPU-7** **Legacy unchecked; verify status:** [P2] Implement compact material and instance tables
- [ ] **GPU-8** **Legacy unchecked; verify status:** [P2] Investigate mesh shaders with conventional fallback
- [ ] **GPU-9** **Legacy unchecked; verify status:** [P2] Investigate task/mesh shader-based cluster dispatch
- [ ] **GPU-10** **Legacy unchecked; verify status:** [P2] Investigate sparse resources and tiled texture residency
- [ ] **GPU-11** **Legacy unchecked; verify status:** [P2] Implement GPU memory defragmentation and streaming budgets
- [ ] **GPU-12** **Legacy unchecked; verify status:** [P2] Investigate work graphs where supported
- [ ] **GPU-13** **Legacy unchecked; verify status:** [P2] Add variable-rate shading with edge and temporal quality gates
- [ ] **GPU-14** **Legacy unchecked; verify status:** [P2] Evaluate FP16 and mixed precision against FP32 reference
- [ ] **GPU-15** **Legacy unchecked; verify status:** [P2] Add pipeline prewarming and asynchronous compilation
- [ ] **GPU-16** **Legacy unchecked; verify status:** [P2] Add shader permutation budget and dead-variant reporting
- [ ] **GPU-17** **Legacy unchecked; verify status:** [P2] Support robust multi-window and multi-view rendering
- [ ] **GPU-18** **Legacy unchecked; verify status:** [P3] Investigate foveated rendering
- [ ] **GPU-19** **Legacy unchecked; verify status:** [P3] Investigate explicit multi-GPU scheduling only if justified
- [ ] **GPU-20** **Legacy unchecked; verify status:** [P3] Explore software rasterization of microtriangles

#### 25. Asset scalability and content build (DATA)

- [ ] **DATA-1** **Legacy unchecked; verify status:** [P1] Define canonical asset coordinate, units and naming conventions
- [ ] **DATA-2** **Legacy unchecked; verify status:** [P1] Add asset provenance, hashes and license metadata
- [ ] **DATA-3** **Legacy unchecked; verify status:** [P1] Add deterministic import manifests and reproducible conversion
- [ ] **DATA-4** **Legacy unchecked; verify status:** [P1] Add malformed asset corpus and parser fuzz tests
- [ ] **DATA-5** **Legacy unchecked; verify status:** [P1] Add mesh repair and non-manifold diagnostics
- [ ] **DATA-6** **Legacy unchecked; verify status:** [P1] Add incremental content cache and dependency invalidation
- [ ] **DATA-7** **Legacy unchecked; verify status:** [P1] Add texture channel packing and color-space checks
- [ ] **DATA-8** **Legacy unchecked; verify status:** [P1] Add image mip generation quality tests
- [ ] **DATA-9** **Legacy unchecked; verify status:** [P2] Add KTX2/Basis Universal and GPU format transcoding
- [ ] **DATA-10** **Legacy unchecked; verify status:** [P2] Add mesh compression and streaming-friendly binary assets
- [ ] **DATA-11** **Legacy unchecked; verify status:** [P2] Add texture streaming with per-material priorities
- [ ] **DATA-12** **Legacy unchecked; verify status:** [P2] Add content-addressed asset storage
- [ ] **DATA-13** **Legacy unchecked; verify status:** [P2] Add import presets for photogrammetry, CAD and foliage
- [ ] **DATA-14** **Legacy unchecked; verify status:** [P2] Add procedural material baking tools
- [ ] **DATA-15** **Legacy unchecked; verify status:** [P2] Add scene templates and prefab overrides
- [ ] **DATA-16** **Legacy unchecked; verify status:** [P2] Add packaging of platform-specific cooked content
- [ ] **DATA-17** **Legacy unchecked; verify status:** [P3] Add distributed asset baking and build cache
- [ ] **DATA-18** **Legacy unchecked; verify status:** [P3] Add plugin-defined importer contracts
- [ ] **DATA-19** **Legacy unchecked; verify status:** [P3] Add large-content migration and rollback tools

#### 26. Simulation and runtime systems (SIM)

- [ ] **SIM-1** **Legacy unchecked; verify status:** [P2] Define fixed timestep and interpolation contracts
- [ ] **SIM-2** **Legacy unchecked; verify status:** [P2] Add spatial queries and collision layer filtering
- [ ] **SIM-3** **Legacy unchecked; verify status:** [P2] Add triggers and overlap events
- [ ] **SIM-4** **Legacy unchecked; verify status:** [P2] Add kinematic platforms and moving obstacles
- [ ] **SIM-5** **Legacy unchecked; verify status:** [P2] Add physical material properties
- [ ] **SIM-6** **Legacy unchecked; verify status:** [P2] Add buoyancy and fluid interaction
- [ ] **SIM-7** **Legacy unchecked; verify status:** [P2] Add navigation obstacle updates and off-mesh links
- [ ] **SIM-8** **Legacy unchecked; verify status:** [P2] Add animation retargeting and root motion
- [ ] **SIM-9** **Legacy unchecked; verify status:** [P2] Add animation events and pose caching
- [ ] **SIM-10** **Legacy unchecked; verify status:** [P2] Add facial animation and blend shapes
- [ ] **SIM-11** **Legacy unchecked; verify status:** [P2] Add crowd movement and avoidance
- [ ] **SIM-12** **Legacy unchecked; verify status:** [P2] Add behavior trees and utility AI
- [ ] **SIM-13** **Legacy unchecked; verify status:** [P2] Add save-game serialization and versioning
- [ ] **SIM-14** **Legacy unchecked; verify status:** [P2] Add input rebinding and controller support
- [ ] **SIM-15** **Legacy unchecked; verify status:** [P2] Add local multiplayer input separation
- [ ] **SIM-16** **Legacy unchecked; verify status:** [P2] Add resource-aware audio streaming and mixing
- [ ] **SIM-17** **Legacy unchecked; verify status:** [P2] Add audio buses, effects and voice prioritization
- [ ] **SIM-18** **Legacy unchecked; verify status:** [P3] Add procedural animation and motion matching research
- [ ] **SIM-19** **Legacy unchecked; verify status:** [P3] Add deterministic rollback networking research
- [ ] **SIM-20** **Legacy unchecked; verify status:** [P3] Add large-scale crowd simulation

#### 27. Networking and online services (NET)

- [ ] **NET-1** **Legacy unchecked; verify status:** [P3] Define replication authority and ownership contracts
- [ ] **NET-2** **Legacy unchecked; verify status:** [P3] Implement transport abstraction and reliable/unreliable channels
- [ ] **NET-3** **Legacy unchecked; verify status:** [P3] Implement snapshots, interpolation and prediction
- [ ] **NET-4** **Legacy unchecked; verify status:** [P3] Implement server reconciliation
- [ ] **NET-5** **Legacy unchecked; verify status:** [P3] Implement interest management and relevance filtering
- [ ] **NET-6** **Legacy unchecked; verify status:** [P3] Implement bandwidth budgets and packet loss simulation
- [ ] **NET-7** **Legacy unchecked; verify status:** [P3] Add headless dedicated server build
- [ ] **NET-8** **Legacy unchecked; verify status:** [P3] Implement session discovery and connection lifecycle
- [ ] **NET-9** **Legacy unchecked; verify status:** [P3] Add reconnect and graceful disconnect behavior
- [ ] **NET-10** **Legacy unchecked; verify status:** [P3] Add network protocol versioning
- [ ] **NET-11** **Legacy unchecked; verify status:** [P3] Add input validation and abuse-resistant server boundaries
- [ ] **NET-12** **Legacy unchecked; verify status:** [P3] Add network replay and debugging tools
- [ ] **NET-13** **Legacy unchecked; verify status:** [P3] Add latency and jitter regression tests
- [ ] **NET-14** **Legacy unchecked; verify status:** [P3] Add multiplayer sample and deployment documentation

#### 28. Advanced creator workflow (EDIT)

- [ ] **EDIT-1** **Legacy unchecked; verify status:** [P2] Add editor selection and picking with object IDs
- [ ] **EDIT-2** **Legacy unchecked; verify status:** [P2] Add multi-selection and hierarchy reparenting
- [ ] **EDIT-3** **Legacy unchecked; verify status:** [P2] Add property editing with validated transactions
- [ ] **EDIT-4** **Legacy unchecked; verify status:** [P2] Add prefab instance override inspection
- [ ] **EDIT-5** **Legacy unchecked; verify status:** [P2] Add scene search and filtering
- [ ] **EDIT-6** **Legacy unchecked; verify status:** [P2] Add editor camera bookmarks
- [ ] **EDIT-7** **Legacy unchecked; verify status:** [P2] Add asset thumbnail generation
- [ ] **EDIT-8** **Legacy unchecked; verify status:** [P2] Add light, shadow and GI debug view toggles
- [ ] **EDIT-9** **Legacy unchecked; verify status:** [P2] Add real-time GPU/CPU profiler panels
- [ ] **EDIT-10** **Legacy unchecked; verify status:** [P2] Add scene validation and issue navigation
- [ ] **EDIT-11** **Legacy unchecked; verify status:** [P2] Add editor theme, localization and keyboard shortcuts
- [ ] **EDIT-12** **Legacy unchecked; verify status:** [P2] Add dockable panels and workspace layouts
- [ ] **EDIT-13** **Legacy unchecked; verify status:** [P2] Add crash-safe autosave and recovery
- [ ] **EDIT-14** **Legacy unchecked; verify status:** [P2] Add bulk asset operations with undo
- [ ] **EDIT-15** **Legacy unchecked; verify status:** [P3] Add node-based shader authoring with compilation diagnostics
- [ ] **EDIT-16** **Legacy unchecked; verify status:** [P3] Add sequencer with keyframes and camera cuts
- [ ] **EDIT-17** **Legacy unchecked; verify status:** [P3] Add cinematic offline export with deterministic timing
- [ ] **EDIT-18** **Legacy unchecked; verify status:** [P3] Add procedural world authoring graphs
- [ ] **EDIT-19** **Legacy unchecked; verify status:** [P3] Add editor extension and plugin SDK
- [ ] **EDIT-20** **Legacy unchecked; verify status:** [P3] Add collaborative editing with conflict resolution

#### 29. Future platform and deployment (PORT)

- [ ] **PORT-1** **Legacy unchecked; verify status:** [P1] Establish headless CI software rendering fallback
- [ ] **PORT-2** **Legacy unchecked; verify status:** [P1] Define minimum supported GPU feature levels
- [ ] **PORT-3** **Legacy unchecked; verify status:** [P1] Add explicit capability matrix for each backend
- [ ] **PORT-4** **Legacy unchecked; verify status:** [P1] Add automated shader fallback verification
- [ ] **PORT-5** **Legacy unchecked; verify status:** [P2] Qualify native Linux Vulkan builds
- [ ] **PORT-6** **Legacy unchecked; verify status:** [P2] Add Linux windowing and input integration
- [ ] **PORT-7** **Legacy unchecked; verify status:** [P2] Qualify macOS strategy through a documented backend or translation layer
- [ ] **PORT-8** **Legacy unchecked; verify status:** [P2] Qualify ARM64 builds and architecture-specific optimizations
- [ ] **PORT-9** **Legacy unchecked; verify status:** [P2] Add Android Vulkan capability tiers and thermal budgets
- [ ] **PORT-10** **Legacy unchecked; verify status:** [P2] Evaluate iOS deployment feasibility and backend requirements
- [ ] **PORT-11** **Legacy unchecked; verify status:** [P2] Improve WebGPU feature negotiation and browser memory behavior
- [ ] **PORT-12** **Legacy unchecked; verify status:** [P2] Add portable file system and path handling tests
- [ ] **PORT-13** **Legacy unchecked; verify status:** [P2] Add high-DPI and multi-monitor support
- [ ] **PORT-14** **Legacy unchecked; verify status:** [P2] Add controller and accessibility testing across platforms
- [ ] **PORT-15** **Legacy unchecked; verify status:** [P3] Evaluate OpenXR and stereo rendering
- [ ] **PORT-16** **Legacy unchecked; verify status:** [P3] Add VR latency and comfort validation
- [ ] **PORT-17** **Legacy unchecked; verify status:** [P3] Explore AR integration with platform-native tracking
- [ ] **PORT-18** **Legacy unchecked; verify status:** [P3] Investigate handheld performance presets
- [ ] **PORT-19** **Legacy unchecked; verify status:** [P3] Evaluate console support subject to platform access and licensing

#### 30. Reliability, engineering governance and release expansion (OPS)

- [ ] **OPS-1** **Legacy unchecked; verify status:** [P0] Add machine-readable roadmap status and evidence links
- [ ] **OPS-2** **Legacy unchecked; verify status:** [P0] Establish baseline snapshots without resetting existing changes
- [ ] **OPS-3** **Legacy unchecked; verify status:** [P1] Add clean-build and incremental-build timing reports
- [ ] **OPS-4** **Legacy unchecked; verify status:** [P1] Add sanitizers and static analysis on supported toolchains
- [ ] **OPS-5** **Legacy unchecked; verify status:** [P1] Add fuzzing for asset, scene and shader parsers
- [ ] **OPS-6** **Legacy unchecked; verify status:** [P1] Add dependency lockfiles and supply-chain inventory
- [ ] **OPS-7** **Legacy unchecked; verify status:** [P1] Add automated third-party license notices
- [ ] **OPS-8** **Legacy unchecked; verify status:** [P1] Add resource lifetime stress and resize/teardown loops
- [ ] **OPS-9** **Legacy unchecked; verify status:** [P1] Add device-loss and allocation-failure injection tests
- [ ] **OPS-10** **Legacy unchecked; verify status:** [P1] Add long-running thermal-stable soak tests
- [ ] **OPS-11** **Legacy unchecked; verify status:** [P1] Add deterministic random seeds and repeatable capture manifests
- [ ] **OPS-12** **Legacy unchecked; verify status:** [P1] Add failure artifact retention and bisect-friendly test metadata
- [ ] **OPS-13** **Legacy unchecked; verify status:** [P1] Add CI timeout handling and flaky-test quarantine policy
- [ ] **OPS-14** **Legacy unchecked; verify status:** [P1] Add performance baselines keyed by adapter, driver and scene
- [ ] **OPS-15** **Legacy unchecked; verify status:** [P1] Add regression dashboards and release acceptance scorecards
- [ ] **OPS-16** **Legacy unchecked; verify status:** [P1] Add documented contributor code review and testing rules
- [ ] **OPS-17** **Legacy unchecked; verify status:** [P2] Add API compatibility and deprecation policy
- [ ] **OPS-18** **Legacy unchecked; verify status:** [P2] Add signed reproducible release artifacts
- [ ] **OPS-19** **Legacy unchecked; verify status:** [P2] Add secure update and package verification workflow
- [ ] **OPS-20** **Legacy unchecked; verify status:** [P2] Add plugin sandbox and permission model research
- [ ] **OPS-21** **Legacy unchecked; verify status:** [P2] Add crash reports with opt-in privacy controls
- [ ] **OPS-22** **Legacy unchecked; verify status:** [P2] Add documentation versioning and API reference generation
- [ ] **OPS-23** **Legacy unchecked; verify status:** [P2] Add issue templates, security disclosure and contribution guidelines
- [ ] **OPS-24** **Legacy unchecked; verify status:** [P3] Add long-term support release policy
- [ ] **OPS-25** **Legacy unchecked; verify status:** [P3] Add compatibility certification for external projects

#### 31. AI-assisted development and scene diagnostics (AI)

- [ ] **AI-1** **Legacy unchecked; verify status:** [P1] Create explicit scene tool schemas and capability discovery
- [ ] **AI-2** **Legacy unchecked; verify status:** [P1] Add safe transactional scene edits with rollback
- [ ] **AI-3** **Legacy unchecked; verify status:** [P1] Add dry-run previews and change manifests
- [ ] **AI-4** **Legacy unchecked; verify status:** [P1] Add geometry-aware screenshot camera planning
- [ ] **AI-5** **Legacy unchecked; verify status:** [P1] Add automatic close-up selection for suspicious regions
- [ ] **AI-6** **Legacy unchecked; verify status:** [P1] Add semantic object labels and searchable scene inventory
- [ ] **AI-7** **Legacy unchecked; verify status:** [P1] Add calibrated image comparison using stable reference captures
- [ ] **AI-8** **Legacy unchecked; verify status:** [P1] Add scene constraints for circulation and collision clearance
- [ ] **AI-9** **Legacy unchecked; verify status:** [P1] Add repeatable multi-angle defect reports
- [ ] **AI-10** **Legacy unchecked; verify status:** [P1] Add offline batch asset validation and repair proposals
- [ ] **AI-11** **Legacy unchecked; verify status:** [P2] Add asset placement optimization under semantic constraints
- [ ] **AI-12** **Legacy unchecked; verify status:** [P2] Add procedural layout generation with independently verified navigation
- [ ] **AI-13** **Legacy unchecked; verify status:** [P2] Add screenshot annotation and defect-to-object mapping
- [ ] **AI-14** **Legacy unchecked; verify status:** [P2] Add automatic benchmark experiment planning with thermal limits
- [ ] **AI-15** **Legacy unchecked; verify status:** [P2] Add tool-level permission and destructive-action confirmation
- [ ] **AI-16** **Legacy unchecked; verify status:** [P2] Add versioned tool contracts and compatibility tests
- [ ] **AI-17** **Legacy unchecked; verify status:** [P2] Add reproducible agent handoff summaries with evidence links
- [ ] **AI-18** **Legacy unchecked; verify status:** [P3] Add opt-in natural-language editor commands
- [ ] **AI-19** **Legacy unchecked; verify status:** [P3] Add AI-assisted material parameter fitting against reference images
- [ ] **AI-20** **Legacy unchecked; verify status:** [P3] Add procedural level generation with playability gates

#### 32. Showcases, benchmarks and acceptance (DEMO)

- [ ] **DEMO-1** **Legacy unchecked; verify status:** [P1] Build isolated reference scenes for GI, shadows and transparency
- [ ] **DEMO-2** **Legacy unchecked; verify status:** [P1] Build a material stress-test scene with known physical parameters
- [ ] **DEMO-3** **Legacy unchecked; verify status:** [P1] Build a motion-vector and temporal history test course
- [ ] **DEMO-4** **Legacy unchecked; verify status:** [P1] Build a GPU streaming stress scene with unique assets
- [ ] **DEMO-5** **Legacy unchecked; verify status:** [P1] Build a foliage and alpha-test benchmark
- [ ] **DEMO-6** **Legacy unchecked; verify status:** [P1] Build a dense moving-cloud camera path benchmark
- [ ] **DEMO-7** **Legacy unchecked; verify status:** [P1] Build an indoor/outdoor exposure transition benchmark
- [ ] **DEMO-8** **Legacy unchecked; verify status:** [P1] Build repeatable Station 04 walk-through and collision checks
- [ ] **DEMO-9** **Legacy unchecked; verify status:** [P1] Create native-resolution comparison contact sheets
- [ ] **DEMO-10** **Legacy unchecked; verify status:** [P1] Define screenshot defect severity and release blocking thresholds
- [ ] **DEMO-11** **Legacy unchecked; verify status:** [P2] Build a large open-world gameplay demonstration
- [ ] **DEMO-12** **Legacy unchecked; verify status:** [P2] Build an animated character and physics demonstration
- [ ] **DEMO-13** **Legacy unchecked; verify status:** [P2] Build a water and weather demonstration
- [ ] **DEMO-14** **Legacy unchecked; verify status:** [P2] Build a city and night-lighting demonstration
- [ ] **DEMO-15** **Legacy unchecked; verify status:** [P2] Build low-end and high-end graphics preset comparisons
- [ ] **DEMO-16** **Legacy unchecked; verify status:** [P2] Publish reproducible benchmark specifications and capture metadata
- [ ] **DEMO-17** **Legacy unchecked; verify status:** [P2] Create matched Unreal comparison protocol without unsupported superiority claims
- [ ] **DEMO-18** **Legacy unchecked; verify status:** [P3] Build a complete small playable reference game
- [ ] **DEMO-19** **Legacy unchecked; verify status:** [P3] Establish community benchmark submission and validation format
- [ ] **DEMO-20** **Legacy unchecked; verify status:** [P3] Add long-term scene compatibility fixtures

#### 33. Black Cinema — cinematic sequencer and timeline (CINE)

- [ ] **CINE-1** **Legacy unchecked; verify status:** [P1] Define a versioned sequence asset format with stable object bindings and track IDs
- [ ] **CINE-2** **Legacy unchecked; verify status:** [P1] Implement a deterministic sequence evaluation runtime independent of editor UI
- [ ] **CINE-3** **Legacy unchecked; verify status:** [P1] Implement timeline transport: play, pause, stop, scrub, step, loop and playback ranges
- [ ] **CINE-4** **Legacy unchecked; verify status:** [P1] Implement rational frame rates, subframe evaluation and timecode conversion
- [ ] **CINE-5** **Legacy unchecked; verify status:** [P1] Implement transform tracks for position, rotation and scale
- [ ] **CINE-6** **Legacy unchecked; verify status:** [P1] Implement scalar, vector, color, boolean and enum property tracks
- [ ] **CINE-7** **Legacy unchecked; verify status:** [P1] Implement keyframe creation, deletion, duplication and snapping
- [ ] **CINE-8** **Legacy unchecked; verify status:** [P1] Implement step, linear, cubic Hermite and Bezier curve interpolation
- [ ] **CINE-9** **Legacy unchecked; verify status:** [P1] Implement quaternion shortest-path rotation interpolation and rotation continuity
- [ ] **CINE-10** **Legacy unchecked; verify status:** [P1] Implement curve tangent editing, easing, weighted handles and curve extrapolation
- [ ] **CINE-11** **Legacy unchecked; verify status:** [P1] Implement sequence object binding, rebinding, spawnable objects and persistent objects
- [ ] **CINE-12** **Legacy unchecked; verify status:** [P1] Implement track and section blending, weights, overlap rules and additive layers
- [ ] **CINE-13** **Legacy unchecked; verify status:** [P1] Implement event tracks with deterministic seek and replay semantics
- [ ] **CINE-14** **Legacy unchecked; verify status:** [P1] Implement camera tracks and camera cut tracks
- [ ] **CINE-15** **Legacy unchecked; verify status:** [P1] Implement camera lens controls: focal length, aperture, focus distance and sensor size
- [ ] **CINE-16** **Legacy unchecked; verify status:** [P1] Implement camera rigs, dolly paths, look-at targets and smooth camera motion
- [ ] **CINE-17** **Legacy unchecked; verify status:** [P1] Implement visibility, material parameter, light, atmosphere and weather tracks
- [ ] **CINE-18** **Legacy unchecked; verify status:** [P1] Implement animation clip tracks with trim, speed, loop, reverse and blend controls
- [ ] **CINE-19** **Legacy unchecked; verify status:** [P1] Implement audio tracks with waveform previews, fades, sync and markers
- [ ] **CINE-20** **Legacy unchecked; verify status:** [P1] Implement marker, bookmark, chapter and shot metadata
- [ ] **CINE-21** **Legacy unchecked; verify status:** [P1] Implement undoable timeline commands and validated batch editing
- [ ] **CINE-22** **Legacy unchecked; verify status:** [P1] Expose sequence authoring, keyframes and playback through BlackBridge and script APIs
- [ ] **CINE-23** **Legacy unchecked; verify status:** [P1] Implement frame-accurate offline image sequence rendering with fixed simulation time
- [ ] **CINE-24** **Legacy unchecked; verify status:** [P1] Implement resumable render jobs, per-shot manifests and render output validation
- [ ] **CINE-25** **Legacy unchecked; verify status:** [P2] Implement Black Studio timeline panel with track hierarchy, selection and curve editor
- [ ] **CINE-26** **Legacy unchecked; verify status:** [P2] Implement nested sequences, reusable shots, subsequences and master sequences
- [ ] **CINE-27** **Legacy unchecked; verify status:** [P2] Implement shot takes, alternative camera angles and versioned shot review
- [ ] **CINE-28** **Legacy unchecked; verify status:** [P2] Implement animation recording from live gameplay and simulation
- [ ] **CINE-29** **Legacy unchecked; verify status:** [P2] Implement constraint baking and simulation bake tracks
- [ ] **CINE-30** **Legacy unchecked; verify status:** [P2] Implement timeline-triggered particles, physics, decals and procedural generators
- [ ] **CINE-31** **Legacy unchecked; verify status:** [P2] Implement subtitle and caption tracks with localization
- [ ] **CINE-32** **Legacy unchecked; verify status:** [P2] Implement 2D/3D mixed compositing, overlays, fades and letterboxing
- [ ] **CINE-33** **Legacy unchecked; verify status:** [P2] Implement configurable multi-pass cinematic exports: beauty, depth, normals, IDs and motion
- [ ] **CINE-34** **Legacy unchecked; verify status:** [P2] Implement EXR and PNG sequences, optional FFmpeg video/audio muxing and color metadata
- [ ] **CINE-35** **Legacy unchecked; verify status:** [P2] Implement motion-blur shutter sampling, temporal warmup and render-quality overrides
- [ ] **CINE-36** **Legacy unchecked; verify status:** [P2] Implement sequence templates for character scenes, product shots and flythroughs
- [ ] **CINE-37** **Legacy unchecked; verify status:** [P2] Implement cinematic scene validation for clipping, focus, camera clearance and missing assets
- [ ] **CINE-38** **Legacy unchecked; verify status:** [P2] Build a Black Cinema demo with multiple shots, synchronized audio and animated characters
- [ ] **CINE-39** **Legacy unchecked; verify status:** [P3] Investigate non-linear editorial interchange and interchange with external animation tools
- [ ] **CINE-40** **Legacy unchecked; verify status:** [P3] Add collaborative shot review, comments and version comparison
- [ ] **CINE-41** **Legacy unchecked; verify status:** [P3] Investigate virtual production, live camera control and motion capture recording

#### 34. Animation runtime, rigging and character tools (ANIM)

- [ ] **ANIM-1** **Legacy unchecked; verify status:** [P1] Define skeleton, joint hierarchy, bind pose and animation clip contracts
- [ ] **ANIM-2** **Legacy unchecked; verify status:** [P1] Implement robust skeletal animation asset import and validation
- [ ] **ANIM-3** **Legacy unchecked; verify status:** [P1] Implement CPU reference skinning and GPU skinning with matching numerical tests
- [ ] **ANIM-4** **Legacy unchecked; verify status:** [P1] Implement joint transform evaluation and parent-child propagation
- [ ] **ANIM-5** **Legacy unchecked; verify status:** [P1] Implement animation sampling, keyframe interpolation and clip looping
- [ ] **ANIM-6** **Legacy unchecked; verify status:** [P1] Implement animation playback speed, pause, seek and fixed-timestep behavior
- [ ] **ANIM-7** **Legacy unchecked; verify status:** [P1] Implement animation blending, crossfades and additive layers
- [ ] **ANIM-8** **Legacy unchecked; verify status:** [P1] Implement animation masks for upper body, lower body and individual joints
- [ ] **ANIM-9** **Legacy unchecked; verify status:** [P1] Implement root motion extraction and application
- [ ] **ANIM-10** **Legacy unchecked; verify status:** [P1] Implement animated bounds and skinned mesh culling
- [ ] **ANIM-11** **Legacy unchecked; verify status:** [P1] Integrate skinned geometry with shadows, motion vectors and reflection policies
- [ ] **ANIM-12** **Legacy unchecked; verify status:** [P1] Expose rig, bone and animation controls through code and BlackBridge
- [ ] **ANIM-13** **Legacy unchecked; verify status:** [P2] Implement animation state machines and transition rules
- [ ] **ANIM-14** **Legacy unchecked; verify status:** [P2] Implement blend trees and directional locomotion blend spaces
- [ ] **ANIM-15** **Legacy unchecked; verify status:** [P2] Implement IK solvers: two-bone, CCD and FABRIK
- [ ] **ANIM-16** **Legacy unchecked; verify status:** [P2] Implement joint limits, look-at, aim, parent and distance constraints
- [ ] **ANIM-17** **Legacy unchecked; verify status:** [P2] Implement FK/IK switching and constraint blending
- [ ] **ANIM-18** **Legacy unchecked; verify status:** [P2] Implement foot placement, ground alignment and motion warping
- [ ] **ANIM-19** **Legacy unchecked; verify status:** [P2] Implement skeleton retargeting and humanoid mapping
- [ ] **ANIM-20** **Legacy unchecked; verify status:** [P2] Implement morph targets, blend shapes and facial expressions
- [ ] **ANIM-21** **Legacy unchecked; verify status:** [P2] Implement viseme tracks, audio-driven lip sync input and expression blending
- [ ] **ANIM-22** **Legacy unchecked; verify status:** [P2] Implement procedural breathing, gaze, blink and secondary motion
- [ ] **ANIM-23** **Legacy unchecked; verify status:** [P2] Implement runtime rig controls and reusable pose libraries
- [ ] **ANIM-24** **Legacy unchecked; verify status:** [P2] Implement animation events, notifies and gameplay synchronization
- [ ] **ANIM-25** **Legacy unchecked; verify status:** [P2] Implement animation compression, error bounds and streaming
- [ ] **ANIM-26** **Legacy unchecked; verify status:** [P2] Implement ragdoll-to-animation blending and physics-driven joints
- [ ] **ANIM-27** **Legacy unchecked; verify status:** [P2] Implement animation debug visualizations and joint inspector tools
- [ ] **ANIM-28** **Legacy unchecked; verify status:** [P2] Implement pose export, baking and interchange with external tools
- [ ] **ANIM-29** **Legacy unchecked; verify status:** [P2] Build animated furniture, machinery, doors and solar panel demonstrations
- [ ] **ANIM-30** **Legacy unchecked; verify status:** [P2] Build a character locomotion and facial animation qualification scene
- [ ] **ANIM-31** **Legacy unchecked; verify status:** [P3] Investigate motion matching and learned motion synthesis with deterministic fallback
- [ ] **ANIM-32** **Legacy unchecked; verify status:** [P3] Investigate motion capture retargeting and markerless pose input
- [ ] **ANIM-33** **Legacy unchecked; verify status:** [P3] Implement cloth, hair and accessory secondary animation where feasible

#### 35. Code-first procedural 3D modeling and geometry generation (PROC)

- [ ] **PROC-1** **Legacy unchecked; verify status:** [P1] Define a stable procedural geometry API shared by C++ and Python tooling
- [ ] **PROC-2** **Legacy unchecked; verify status:** [P1] Provide a standalone headless Python modeling SDK with concise examples
- [ ] **PROC-3** **Legacy unchecked; verify status:** [P1] Provide a compact declarative JSON scene and geometry format with schema validation
- [ ] **PROC-4** **Legacy unchecked; verify status:** [P1] Define consistent coordinates, units, winding, normals, UVs and tangent conventions
- [ ] **PROC-5** **Legacy unchecked; verify status:** [P1] Implement parameterized primitive builders: box, sphere, cylinder, cone, capsule, plane and torus
- [ ] **PROC-6** **Legacy unchecked; verify status:** [P1] Implement rounded boxes, bevels, chamfers, fillets and inset faces
- [ ] **PROC-7** **Legacy unchecked; verify status:** [P1] Implement polyline, spline and Bezier curve builders
- [ ] **PROC-8** **Legacy unchecked; verify status:** [P1] Implement profile extrusion, sweep, loft, lathe and tube-along-path operations
- [ ] **PROC-9** **Legacy unchecked; verify status:** [P1] Implement reusable transforms, pivots, alignment and local coordinate frames
- [ ] **PROC-10** **Legacy unchecked; verify status:** [P1] Implement mesh merge, weld, split and material assignment operations
- [ ] **PROC-11** **Legacy unchecked; verify status:** [P1] Implement UV generation for planar, box, cylindrical and spherical projections
- [ ] **PROC-12** **Legacy unchecked; verify status:** [P1] Implement automatic smooth and flat normals, tangent generation and hard-edge controls
- [ ] **PROC-13** **Legacy unchecked; verify status:** [P1] Implement material slots and PBR parameter builders with texture binding
- [ ] **PROC-14** **Legacy unchecked; verify status:** [P1] Implement deterministic random seeds, parameter ranges and generation manifests
- [ ] **PROC-15** **Legacy unchecked; verify status:** [P1] Implement named object parts, semantic anchors and attachment points
- [ ] **PROC-16** **Legacy unchecked; verify status:** [P1] Implement dimension-aware snapping and placement against floors, walls and surfaces
- [ ] **PROC-17** **Legacy unchecked; verify status:** [P1] Implement bounding-box, oriented-box and mesh intersection queries
- [ ] **PROC-18** **Legacy unchecked; verify status:** [P1] Implement support-contact, minimum clearance and containment constraints
- [ ] **PROC-19** **Legacy unchecked; verify status:** [P1] Implement procedural scene graph hierarchies, reusable components and instancing
- [ ] **PROC-20** **Legacy unchecked; verify status:** [P1] Implement safe GLB/glTF export and round-trip import validation
- [ ] **PROC-21** **Legacy unchecked; verify status:** [P1] Implement automatic degenerate triangle, bad winding, nonfinite and index-range validation
- [ ] **PROC-22** **Legacy unchecked; verify status:** [P1] Implement non-manifold, hole, self-intersection and duplicate surface diagnostics
- [ ] **PROC-23** **Legacy unchecked; verify status:** [P1] Implement texture aspect ratio and texel-density diagnostics
- [ ] **PROC-24** **Legacy unchecked; verify status:** [P1] Implement automated camera framing and multi-angle preview renders for generated meshes
- [ ] **PROC-25** **Legacy unchecked; verify status:** [P1] Implement geometry metrics: triangles, vertices, material batches, bounds, estimated memory
- [ ] **PROC-26** **Legacy unchecked; verify status:** [P1] Implement a procedural asset test harness with golden images and numeric contracts
- [ ] **PROC-27** **Legacy unchecked; verify status:** [P1] Implement parameter edits and regeneration without replacing unrelated scene geometry
- [ ] **PROC-28** **Legacy unchecked; verify status:** [P1] Implement transaction-based asset writes, backups, dry runs and rollback
- [ ] **PROC-29** **Legacy unchecked; verify status:** [P1] Expose generation, preview, inspection and repair through BlackBridge tool contracts
- [ ] **PROC-30** **Legacy unchecked; verify status:** [P1] Build a reusable examples library for furniture, industrial equipment, plants and architecture
- [ ] **PROC-31** **Legacy unchecked; verify status:** [P2] Implement robust CSG union, difference and intersection with explicit failure reporting
- [ ] **PROC-32** **Legacy unchecked; verify status:** [P2] Implement polygon triangulation, holes, clipping and extruded text
- [ ] **PROC-33** **Legacy unchecked; verify status:** [P2] Implement constrained surface tessellation and mesh simplification
- [ ] **PROC-34** **Legacy unchecked; verify status:** [P2] Implement procedural LOD generation and Black Mesh cluster/page preparation
- [ ] **PROC-35** **Legacy unchecked; verify status:** [P2] Implement procedural normal, roughness, AO and material detail texture baking
- [ ] **PROC-36** **Legacy unchecked; verify status:** [P2] Implement spline cables, pipes, ducts, connectors, fasteners and modular walls
- [ ] **PROC-37** **Legacy unchecked; verify status:** [P2] Implement procedural stairs, railings, windows, doors and room layouts
- [ ] **PROC-38** **Legacy unchecked; verify status:** [P2] Implement botanical branching, leaf variation and vegetation LODs
- [ ] **PROC-39** **Legacy unchecked; verify status:** [P2] Implement parametric furniture with articulated parts and animation-ready pivots
- [ ] **PROC-40** **Legacy unchecked; verify status:** [P2] Implement shape grammars, reusable generator graphs and parameter presets
- [ ] **PROC-41** **Legacy unchecked; verify status:** [P2] Implement generator dependency graphs and incremental rebuild caching
- [ ] **PROC-42** **Legacy unchecked; verify status:** [P2] Implement live preview, parameter inspector and generator graph integration in Black Studio
- [ ] **PROC-43** **Legacy unchecked; verify status:** [P2] Implement procedural scene assembly with collision-aware placement and path clearance
- [ ] **PROC-44** **Legacy unchecked; verify status:** [P2] Implement automatic asset repair suggestions with before/after validation
- [ ] **PROC-45** **Legacy unchecked; verify status:** [P2] Build an end-to-end code-generated showcase without manual mesh editing
- [ ] **PROC-46** **Legacy unchecked; verify status:** [P3] Investigate signed-distance-field modeling and implicit surface extraction
- [ ] **PROC-47** **Legacy unchecked; verify status:** [P3] Investigate differentiable shape fitting against authorized reference images
- [ ] **PROC-48** **Legacy unchecked; verify status:** [P3] Investigate CAD/B-rep import and parametric solid interchange
- [ ] **PROC-49** **Legacy unchecked; verify status:** [P3] Investigate procedural terrain and city generation with runtime streaming

#### 36. AI model integration, generators and engine control (AIM)

- [ ] **AIM-1** **Legacy unchecked; verify status:** [P1] Define a model-neutral tool protocol for local and external AI agents
- [ ] **AIM-2** **Legacy unchecked; verify status:** [P1] Expose versioned machine-readable capabilities, input schemas and structured errors
- [ ] **AIM-3** **Legacy unchecked; verify status:** [P1] Expose scene inventory, stable object IDs, hierarchy, transforms and asset metadata
- [ ] **AIM-4** **Legacy unchecked; verify status:** [P1] Expose selection, spatial queries, mesh statistics and object bounding volumes
- [ ] **AIM-5** **Legacy unchecked; verify status:** [P1] Expose pixel picking, world-position reconstruction and object-ID lookup
- [ ] **AIM-6** **Legacy unchecked; verify status:** [P1] Expose camera creation, movement, framing and multi-angle capture
- [ ] **AIM-7** **Legacy unchecked; verify status:** [P1] Expose depth, normals, albedo, roughness, material IDs, motion and lighting debug buffers
- [ ] **AIM-8** **Legacy unchecked; verify status:** [P1] Expose controlled scene mutations and reversible batch transactions
- [ ] **AIM-9** **Legacy unchecked; verify status:** [P1] Expose procedural geometry SDK operations and asset previews
- [ ] **AIM-10** **Legacy unchecked; verify status:** [P1] Expose Black Cinema timeline, track and keyframe editing operations
- [ ] **AIM-11** **Legacy unchecked; verify status:** [P1] Expose animation clips, skeletons, poses and rig controls
- [ ] **AIM-12** **Legacy unchecked; verify status:** [P1] Expose 2D scene, sprite, tilemap and animation editing operations
- [ ] **AIM-13** **Legacy unchecked; verify status:** [P1] Expose renderer settings, GPU timing, resource usage and validation results
- [ ] **AIM-14** **Legacy unchecked; verify status:** [P1] Implement schema-validated plans, dry runs, diff previews and explicit apply operations
- [ ] **AIM-15** **Legacy unchecked; verify status:** [P1] Implement idempotent request IDs, cancellation, progress and bounded execution
- [ ] **AIM-16** **Legacy unchecked; verify status:** [P1] Implement versioned snapshots, artifact hashes and reproducible job manifests
- [ ] **AIM-17** **Legacy unchecked; verify status:** [P1] Implement permission scopes for read-only inspection, asset generation and scene editing
- [ ] **AIM-18** **Legacy unchecked; verify status:** [P1] Implement confirmation for destructive, expensive, external or publishing actions
- [ ] **AIM-19** **Legacy unchecked; verify status:** [P1] Implement safe workspace boundaries and isolate untrusted scripts, assets and model outputs
- [ ] **AIM-20** **Legacy unchecked; verify status:** [P1] Implement limits on generation size, execution time, VRAM and disk use
- [ ] **AIM-21** **Legacy unchecked; verify status:** [P1] Implement audit logs and human-readable edit summaries without storing secrets
- [ ] **AIM-22** **Legacy unchecked; verify status:** [P1] Implement model adapters with configurable local endpoints and optional external providers
- [ ] **AIM-23** **Legacy unchecked; verify status:** [P1] Implement generator adapter interfaces for text-to-image, image-to-image, texture and mesh generation
- [ ] **AIM-24** **Legacy unchecked; verify status:** [P1] Implement generator adapters for animation, voice, audio and music with appropriate rights checks
- [ ] **AIM-25** **Legacy unchecked; verify status:** [P1] Implement typed artifact import with metadata, provenance and license tracking
- [ ] **AIM-26** **Legacy unchecked; verify status:** [P1] Implement generated asset quarantine, validation and explicit scene promotion
- [ ] **AIM-27** **Legacy unchecked; verify status:** [P1] Implement preview-first workflows for images, generated models and material maps
- [ ] **AIM-28** **Legacy unchecked; verify status:** [P1] Implement automatic checks for overlapping meshes, stretched textures and invalid topology
- [ ] **AIM-29** **Legacy unchecked; verify status:** [P1] Implement reproducible AI agent task handoffs with snapshots and acceptance criteria
- [ ] **AIM-30** **Legacy unchecked; verify status:** [P1] Build a model-independent agent integration test suite with mocked providers
- [ ] **AIM-31** **Legacy unchecked; verify status:** [P2] Implement asynchronous in-engine job queue with cancellation and visible status
- [ ] **AIM-32** **Legacy unchecked; verify status:** [P2] Implement local model inference integration with GPU memory arbitration
- [ ] **AIM-33** **Legacy unchecked; verify status:** [P2] Implement configurable model profiles, capability discovery and fallback adapters
- [ ] **AIM-34** **Legacy unchecked; verify status:** [P2] Implement reference-conditioned generation using explicitly supplied assets
- [ ] **AIM-35** **Legacy unchecked; verify status:** [P2] Implement AI-assisted texture-to-PBR channel estimation with physical validation
- [ ] **AIM-36** **Legacy unchecked; verify status:** [P2] Implement AI-generated mesh retopology and LOD workflow with quality gates
- [ ] **AIM-37** **Legacy unchecked; verify status:** [P2] Implement text-to-animation and pose-to-animation adapter workflows
- [ ] **AIM-38** **Legacy unchecked; verify status:** [P2] Implement AI-assisted cinematic shot planning and camera paths with clearance constraints
- [ ] **AIM-39** **Legacy unchecked; verify status:** [P2] Implement model-generated dialogue, subtitles and lip-sync timeline integration
- [ ] **AIM-40** **Legacy unchecked; verify status:** [P2] Implement natural-language scene editing through approved structured commands
- [ ] **AIM-41** **Legacy unchecked; verify status:** [P2] Implement agent-controlled in-editor preview sessions and feedback loops
- [ ] **AIM-42** **Legacy unchecked; verify status:** [P2] Implement multi-agent task coordination with ownership and conflict detection
- [ ] **AIM-43** **Legacy unchecked; verify status:** [P2] Implement opt-in generated NPC dialogue with latency budgets and offline fallback
- [ ] **AIM-44** **Legacy unchecked; verify status:** [P2] Build an end-to-end agent demo: generate, place, animate, light, inspect and revise an asset
- [ ] **AIM-45** **Legacy unchecked; verify status:** [P3] Investigate learned procedural modeling tools and reference-guided generation
- [ ] **AIM-46** **Legacy unchecked; verify status:** [P3] Investigate embodied scene agents for simulation and gameplay testing
- [ ] **AIM-47** **Legacy unchecked; verify status:** [P3] Investigate local on-device creative model optimization under explicit resource budgets

#### 37. 2D game engine and hybrid 2D/3D rendering (D2)

- [ ] **D2-1** **Legacy unchecked; verify status:** [P1] Define 2D world coordinates, pixels-per-unit, layering and camera conventions
- [ ] **D2-2** **Legacy unchecked; verify status:** [P1] Implement orthographic cameras, viewport scaling and pixel-perfect rendering
- [ ] **D2-3** **Legacy unchecked; verify status:** [P1] Implement efficient sprite rendering with tint, flip, pivots and UV regions
- [ ] **D2-4** **Legacy unchecked; verify status:** [P1] Implement sprite batching, texture atlases and instancing
- [ ] **D2-5** **Legacy unchecked; verify status:** [P1] Implement 2D transform hierarchies and scene composition
- [ ] **D2-6** **Legacy unchecked; verify status:** [P1] Implement deterministic sorting layers, order-in-layer and transparency rules
- [ ] **D2-7** **Legacy unchecked; verify status:** [P1] Implement sprite import, sprite sheet slicing and atlas metadata
- [ ] **D2-8** **Legacy unchecked; verify status:** [P1] Implement nearest-neighbor and filtered sampling policies for pixel art and HD sprites
- [ ] **D2-9** **Legacy unchecked; verify status:** [P1] Implement render-target scaling, integer scaling and letterboxing
- [ ] **D2-10** **Legacy unchecked; verify status:** [P1] Implement 2D scene serialization and asset references
- [ ] **D2-11** **Legacy unchecked; verify status:** [P1] Implement 2D input mapping, pointer picking and screen-to-world conversion
- [ ] **D2-12** **Legacy unchecked; verify status:** [P1] Implement 2D collision shapes: rectangle, circle, capsule and polygon
- [ ] **D2-13** **Legacy unchecked; verify status:** [P1] Implement 2D collision layers, overlap queries and trigger events
- [ ] **D2-14** **Legacy unchecked; verify status:** [P1] Implement 2D rigid-body integration with fixed-timestep simulation
- [ ] **D2-15** **Legacy unchecked; verify status:** [P1] Implement 2D character movement, slopes, platforms and one-way collisions
- [ ] **D2-16** **Legacy unchecked; verify status:** [P1] Implement tilemap assets, tile layers and grid coordinates
- [ ] **D2-17** **Legacy unchecked; verify status:** [P1] Implement tilemap collision generation and batched rendering
- [ ] **D2-18** **Legacy unchecked; verify status:** [P1] Implement reusable tile palettes and tile placement via code
- [ ] **D2-19** **Legacy unchecked; verify status:** [P1] Implement parallax backgrounds and multi-layer scrolling
- [ ] **D2-20** **Legacy unchecked; verify status:** [P1] Implement text and UI rendering with font atlases and layout controls
- [ ] **D2-21** **Legacy unchecked; verify status:** [P1] Implement 2D particles, trails and simple effects
- [ ] **D2-22** **Legacy unchecked; verify status:** [P1] Implement 2D debug drawing, collision outlines and camera bounds
- [ ] **D2-23** **Legacy unchecked; verify status:** [P1] Implement headless 2D testing and deterministic screenshot fixtures
- [ ] **D2-24** **Legacy unchecked; verify status:** [P1] Expose 2D game creation, scene editing and sprite control through code and BlackBridge
- [ ] **D2-25** **Legacy unchecked; verify status:** [P2] Implement 2D editor viewport, tilemap painting and sprite selection
- [ ] **D2-26** **Legacy unchecked; verify status:** [P2] Implement autotiling, terrain brushes and procedural map generation
- [ ] **D2-27** **Legacy unchecked; verify status:** [P2] Implement 2D skeletal and mesh-deformed sprite rendering
- [ ] **D2-28** **Legacy unchecked; verify status:** [P2] Implement normal-mapped sprites, 2D lights and 2D shadow casters
- [ ] **D2-29** **Legacy unchecked; verify status:** [P2] Implement 2D post-processing, outlines, masks, clipping and distortion shaders
- [ ] **D2-30** **Legacy unchecked; verify status:** [P2] Implement vector shape drawing and signed-distance-field UI
- [ ] **D2-31** **Legacy unchecked; verify status:** [P2] Implement navigation grids and 2D pathfinding
- [ ] **D2-32** **Legacy unchecked; verify status:** [P2] Implement touch, controller and desktop input support
- [ ] **D2-33** **Legacy unchecked; verify status:** [P2] Implement 2D audio positioning and interactive sound triggers
- [ ] **D2-34** **Legacy unchecked; verify status:** [P2] Implement 2D camera smoothing, bounds, shake and follow targets
- [ ] **D2-35** **Legacy unchecked; verify status:** [P2] Implement 2.5D rendering with sprites in 3D scenes and depth-aware composition
- [ ] **D2-36** **Legacy unchecked; verify status:** [P2] Implement 2D UI overlays inside 3D games and Black Cinema sequences
- [ ] **D2-37** **Legacy unchecked; verify status:** [P2] Build playable platformer, top-down and pixel-art reference games
- [ ] **D2-38** **Legacy unchecked; verify status:** [P2] Qualify 2D runtime across native and supported web/mobile backends
- [ ] **D2-39** **Legacy unchecked; verify status:** [P3] Investigate high-volume 2D simulations and GPU-driven sprite worlds

#### 38. 2D animation, motion graphics and hybrid cinematics (A2)

- [ ] **A2-1** **Legacy unchecked; verify status:** [P1] Define sprite animation clip assets with frame durations and loop rules
- [ ] **A2-2** **Legacy unchecked; verify status:** [P1] Implement frame-by-frame sprite playback with deterministic timing
- [ ] **A2-3** **Legacy unchecked; verify status:** [P1] Implement sprite animation states, transitions and playback events
- [ ] **A2-4** **Legacy unchecked; verify status:** [P1] Implement sprite sheet generation and trimming with stable pivots
- [ ] **A2-5** **Legacy unchecked; verify status:** [P1] Implement keyframed 2D position, rotation, scale, color and opacity
- [ ] **A2-6** **Legacy unchecked; verify status:** [P1] Implement easing functions, curves and motion paths
- [ ] **A2-7** **Legacy unchecked; verify status:** [P1] Implement 2D hierarchical cutout rigs with pivot-based joints
- [ ] **A2-8** **Legacy unchecked; verify status:** [P1] Implement 2D skeletal weights, mesh deformation and inverse kinematics
- [ ] **A2-9** **Legacy unchecked; verify status:** [P1] Implement 2D animation layers, additive motion and blend controls
- [ ] **A2-10** **Legacy unchecked; verify status:** [P1] Implement frame, bone and expression tracks in Black Cinema
- [ ] **A2-11** **Legacy unchecked; verify status:** [P1] Implement synchronized audio and 2D lip-sync viseme tracks
- [ ] **A2-12** **Legacy unchecked; verify status:** [P1] Implement reusable facial expression sets, blinks and eye tracking inputs
- [ ] **A2-13** **Legacy unchecked; verify status:** [P1] Implement 2D scene preview, camera framing and timeline scrubbing
- [ ] **A2-14** **Legacy unchecked; verify status:** [P1] Implement compositing of sprites, vector shapes, text and overlays
- [ ] **A2-15** **Legacy unchecked; verify status:** [P1] Implement 2D mask, matte, clipping and layer blending controls
- [ ] **A2-16** **Legacy unchecked; verify status:** [P1] Implement animated text, titles, credits and kinetic typography
- [ ] **A2-17** **Legacy unchecked; verify status:** [P1] Expose frame, layer, rig and keyframe generation via code and AI tool APIs
- [ ] **A2-18** **Legacy unchecked; verify status:** [P1] Implement deterministic render export for transparent PNG sequences
- [ ] **A2-19** **Legacy unchecked; verify status:** [P2] Implement onion-skin views and frame drawing/import workflows
- [ ] **A2-20** **Legacy unchecked; verify status:** [P2] Implement 2D dope sheet, curve editor and animation workspace in Black Studio
- [ ] **A2-21** **Legacy unchecked; verify status:** [P2] Implement reusable motion graphics templates and transitions
- [ ] **A2-22** **Legacy unchecked; verify status:** [P2] Implement vector path animation and shape morphing
- [ ] **A2-23** **Legacy unchecked; verify status:** [P2] Implement procedural 2D asset generation from curves and geometry primitives
- [ ] **A2-24** **Legacy unchecked; verify status:** [P2] Implement particle-driven motion graphics and audio-reactive parameter tracks
- [ ] **A2-25** **Legacy unchecked; verify status:** [P2] Implement layered character rigs with facial deformation and mouth shapes
- [ ] **A2-26** **Legacy unchecked; verify status:** [P2] Implement 2D/3D mixed scenes with proper camera and compositing controls
- [ ] **A2-27** **Legacy unchecked; verify status:** [P2] Implement animated GIF and video export through optional encoding tools
- [ ] **A2-28** **Legacy unchecked; verify status:** [P2] Implement 2D character animation and motion graphics benchmark fixtures
- [ ] **A2-29** **Legacy unchecked; verify status:** [P2] Build a short animated film using Black Cinema with both 2D and 3D elements
- [ ] **A2-30** **Legacy unchecked; verify status:** [P3] Investigate import and interchange with external 2D animation formats
- [ ] **A2-31** **Legacy unchecked; verify status:** [P3] Investigate reference-driven 2D pose generation with constrained rig output

### Asset pipeline and interoperability

Source: [BLACK_ASSET_PIPELINE_ROADMAP.md](BLACK_ASSET_PIPELINE_ROADMAP.md).

#### 1. Essential 3D interchange (highest priority)

- [x] **BAP-F001** **Source records scoped completion:** / M1 — glTF 2.0 — .glb, .gltf - **COMPLETE - verified native support (glTF core supported static/rig/morph, exact supported curves, cooked runtime). Advanced extensions and physical Linux graphics remain separate gates.**
- [x] **BAP-F002** **Source records scoped completion:** / M1 — Autodesk FBX — .fbx - **COMPLETE - verified native support (supported rigid/skin/morph/texture, event-aware cooking and PBR). Unsupported deformers and general FBX curve fidelity remain separate gates.**
- [x] **BAP-F003** **Source records scoped completion:** / M1 — Wavefront geometry and materials — .obj, .mtl - **COMPLETE - verified native support (polygon geometry, material partitions, supported maps/shared UV transforms, offline runtime). Advanced/free-form semantics remain separate gates.**
- [ ] **BAP-F004** **Legacy unchecked; verify status:** / M2 — OpenUSD — .usd, .usda, .usdc, .usdz - **Bounded profile qualified through Batch 27; universal production open: four pinned SDK container routes, bounded local composition/PBR/UV graphs, strict closed USDZ on Linux, native editable mapped/indexed classicLinear and rigid DQS skeletons, linked logical morphs and transform animation, explicit affine DQS SDK bake, source-free CPU and physical Windows Vulkan/D3D12, registry/reimport/rollback. General shader graphs/composition and additional semantics, strict Windows, physical Linux GPU and independent release/performance qualification remain.**
- [ ] **BAP-F005** **Legacy unchecked; verify status:** / M2 — Blender — .blend - **Bounded profile qualified through Batch 27; universal production open: trusted pinned Blender 5.2.2 LTS/5.3.0 external authoring conversion (not a native .blend parser), raw/compressed, evaluated supported modifiers/rigs and relative shape-key animation, mixed skeletal+morph cooked playback, registry/reimport. Full strict source isolation, arbitrary scenes/modifiers/NLA and independent platform/editor breadth remain.**
- [ ] **BAP-F006** **Legacy unchecked; verify status:** / M2 — Alembic animation / geometry cache — .abc - **Bounded profile qualified through Batch 27; universal production open: native optional Ogawa SDK 1.8.13, animated polygon topology/visibility, local acyclic instance hierarchy, streaming read and strict Linux cook, transactional reimport and source-free Windows Vulkan/D3D12 and Linux CPU playback. Genuine upstream HDF5 archives explicitly refused; additional schemas, streaming writer, strict Windows and physical Linux GPU remain.**
- [ ] **BAP-F007** **Legacy unchecked; verify status:** / M3 — COLLADA — .dae
- [ ] **BAP-F008** **Legacy unchecked; verify status:** / M3 — Polygon meshes and scans — .ply
- [ ] **BAP-F009** **Legacy unchecked; verify status:** / M3 — Stereolithography — .stl
- [ ] **BAP-F010** **Legacy unchecked; verify status:** / M3 — Legacy 3D Studio — .3ds
- [ ] **BAP-F011** **Legacy unchecked; verify status:** / M3 — Modern 3D printing — .3mf
- [ ] **BAP-F012** **Legacy unchecked; verify status:** / M3 — X3D and VRML — .x3d, .x3dv, .wrl
- [ ] **BAP-F013** **Legacy unchecked; verify status:** / M3 — Object File Format — .off
- [ ] **BAP-F014** **Legacy unchecked; verify status:** / M3 — OpenGEX — .ogex

#### 2. Professional artist source formats

- [ ] **BAP-F015** **Legacy unchecked; verify status:** / M4 — Autodesk Maya — .ma, .mb
- [ ] **BAP-F016** **Legacy unchecked; verify status:** / M4 — Autodesk 3ds Max — .max
- [ ] **BAP-F017** **Legacy unchecked; verify status:** / M4 — Cinema 4D — .c4d
- [ ] **BAP-F018** **Legacy unchecked; verify status:** / M4 — Houdini — .hip, .hiplc, .hipnc
- [ ] **BAP-F019** **Legacy unchecked; verify status:** / M4 — LightWave — .lwo, .lws
- [ ] **BAP-F020** **Legacy unchecked; verify status:** / M4 — Modo — .lxo
- [ ] **BAP-F021** **Legacy unchecked; verify status:** / M4 — ZBrush — .zpr, .ztl
- [ ] **BAP-F022** **Legacy unchecked; verify status:** / M4 — SketchUp — .skp
- [ ] **BAP-F023** **Legacy unchecked; verify status:** / M4 — Rhino — .3dm

#### 3. Game assets and animation

- [ ] **BAP-F024** **Legacy unchecked; verify status:** / M2 — BVH motion capture — .bvh
- [ ] **BAP-F025** **Legacy unchecked; verify status:** / M2 — Acclaim motion capture — .amc, .asf
- [ ] **BAP-F026** **Legacy unchecked; verify status:** / M3 — Inter-Quake Model — .iqm
- [ ] **BAP-F027** **Legacy unchecked; verify status:** / M3 — Quake/Doom legacy models and animations — .md2, .md3, .md5mesh, .md5anim
- [ ] **BAP-F028** **Legacy unchecked; verify status:** / M3 — Valve workflows — .smd, .dmx
- [ ] **BAP-F029** **Legacy unchecked; verify status:** / M3 — DirectX legacy meshes — .x
- [ ] **BAP-F030** **Legacy unchecked; verify status:** / M3 — OGRE — .mesh, .mesh.xml
- [ ] **BAP-F031** **Legacy unchecked; verify status:** / M3 — MilkShape 3D — .ms3d
- [ ] **BAP-F032** **Legacy unchecked; verify status:** / M3 — Blitz3D — .b3d
- [ ] **BAP-F033** **Legacy unchecked; verify status:** / M3 — MikuMikuDance models and animation — .pmx, .pmd, .vmd
- [ ] **BAP-F034** **Legacy unchecked; verify status:** / M2 — VRM humanoid avatars (glTF-based) — .vrm

#### 4. CAD, architecture and engineering

- [ ] **BAP-F035** **Legacy unchecked; verify status:** / M4 — STEP — .step, .stp
- [ ] **BAP-F036** **Legacy unchecked; verify status:** / M4 — IGES — .iges, .igs
- [ ] **BAP-F037** **Legacy unchecked; verify status:** / M4 — AutoCAD DWG/DXF — .dwg, .dxf
- [ ] **BAP-F038** **Legacy unchecked; verify status:** / M4 — Industry Foundation Classes (IFC) — .ifc
- [ ] **BAP-F039** **Legacy unchecked; verify status:** / M4 — ACIS — .sat, .sab
- [ ] **BAP-F040** **Legacy unchecked; verify status:** / M4 — Parasolid — .x_t, .x_b
- [ ] **BAP-F041** **Legacy unchecked; verify status:** / M4 — SolidWorks — .sldprt, .sldasm
- [ ] **BAP-F042** **Legacy unchecked; verify status:** / M4 — Inventor — .ipt, .iam
- [ ] **BAP-F043** **Legacy unchecked; verify status:** / M4 — Revit — .rvt, .rfa
- [ ] **BAP-F044** **Legacy unchecked; verify status:** / M4 — CATIA — .CATPart, .CATProduct
- [ ] **BAP-F045** **Legacy unchecked; verify status:** / M4 — FreeCAD — .FCStd
- [ ] **BAP-F046** **Legacy unchecked; verify status:** / M4 — BREP — .brep
- [ ] **BAP-F047** **Legacy unchecked; verify status:** / M4 — JT — .jt
- [ ] **BAP-F048** **Legacy unchecked; verify status:** / M4 — AMF — .amf

#### 5. Scanning, terrain and advanced geometry

- [ ] **BAP-F049** **Legacy unchecked; verify status:** / M5 — LiDAR — .las, .laz
- [ ] **BAP-F050** **Legacy unchecked; verify status:** / M5 — Laser scans — .e57
- [ ] **BAP-F051** **Legacy unchecked; verify status:** / M5 — Point clouds — .pcd
- [ ] **BAP-F052** **Legacy unchecked; verify status:** / M5 — Point data — .xyz, .pts
- [ ] **BAP-F053** **Legacy unchecked; verify status:** / M5 — Polygon / point cloud / Gaussian splat PLY (specific schemas) — .ply
- [ ] **BAP-F054** **Legacy unchecked; verify status:** / M5 — Gaussian splats (explicit format variants) — .splat
- [ ] **BAP-F055** **Legacy unchecked; verify status:** / M5 — Sparse volumetric data — .vdb
- [ ] **BAP-F056** **Legacy unchecked; verify status:** / M5 — Voxel models — .vox
- [ ] **BAP-F057** **Legacy unchecked; verify status:** / M5 — Digital elevation data — .dem, .hgt
- [ ] **BAP-F058** **Legacy unchecked; verify status:** / M5 — GeoTIFF terrain imagery where georeferencing is present — .tif, .tiff

#### 6. Standard texture and image formats

- [ ] **BAP-F059** **Legacy unchecked; verify status:** / M1 — PNG — .png
- [ ] **BAP-F060** **Legacy unchecked; verify status:** / M1 — JPEG — .jpg, .jpeg
- [ ] **BAP-F061** **Legacy unchecked; verify status:** / M1 — WebP — .webp
- [ ] **BAP-F062** **Legacy unchecked; verify status:** / M1 — Targa — .tga
- [ ] **BAP-F063** **Legacy unchecked; verify status:** / M3 — Bitmap — .bmp
- [ ] **BAP-F064** **Legacy unchecked; verify status:** / M1 — TIFF — .tif, .tiff
- [ ] **BAP-F065** **Legacy unchecked; verify status:** / M3 — AVIF — .avif
- [ ] **BAP-F066** **Legacy unchecked; verify status:** / M3 — HEIF — .heif, .heic
- [ ] **BAP-F067** **Legacy unchecked; verify status:** / M3 — GIF — .gif
- [ ] **BAP-F068** **Legacy unchecked; verify status:** / M3 — JPEG 2000 — .jp2, .j2k
- [ ] **BAP-F069** **Legacy unchecked; verify status:** / M3 — JPEG XL — .jxl
- [ ] **BAP-F070** **Legacy unchecked; verify status:** / M3 — Netpbm — .ppm, .pgm, .pbm, .pnm
- [ ] **BAP-F071** **Legacy unchecked; verify status:** / M3 — OpenRaster — .ora
- [ ] **BAP-F072** **Legacy unchecked; verify status:** / M3 — Photoshop — .psd, .psb
- [ ] **BAP-F073** **Legacy unchecked; verify status:** / M3 — Krita — .kra
- [ ] **BAP-F074** **Legacy unchecked; verify status:** / M3 — GIMP — .xcf
- [ ] **BAP-F075** **Legacy unchecked; verify status:** / M3 — Aseprite — .ase, .aseprite
- [ ] **BAP-F076** **Legacy unchecked; verify status:** / M3 — SVG vector assets — .svg (rasterize or use the vector system)

#### 7. GPU-ready textures and HDR

- [ ] **BAP-F077** **Legacy unchecked; verify status:** / M1 — DDS — .dds (compressed textures, mipmaps, arrays, cubemaps)
- [ ] **BAP-F078** **Legacy unchecked; verify status:** / M1 — KTX and KTX2 — .ktx, .ktx2 (cross-platform GPU texture containers)
- [ ] **BAP-F079** **Legacy unchecked; verify status:** / M1 — Basis Universal — .basis (universal texture compression)
- [ ] **BAP-F080** **Legacy unchecked; verify status:** / M1 — ASTC — .astc
- [ ] **BAP-F081** **Legacy unchecked; verify status:** / M3 — PowerVR texture container — .pvr
- [ ] **BAP-F082** **Legacy unchecked; verify status:** / M1 — OpenEXR — .exr (HDR and floating-point images)
- [ ] **BAP-F083** **Legacy unchecked; verify status:** / M1 — Radiance HDR — .hdr (environment maps)
- [ ] **BAP-F084** **Legacy unchecked; verify status:** / M3 — Portable Float Map — .pfm
- [ ] **BAP-F085** **Legacy unchecked; verify status:** / M3 — Cinematic images — .dpx, .cin
- [ ] **BAP-F086** **Legacy unchecked; verify status:** / M3 — Tiled / mipmapped texture caches — .tx

#### GPU texture compression and fallback (not file extensions)

- [ ] **BAP-F087** **Legacy unchecked; verify status:** / M1 — BC1–BC7 (desktop block compression)
- [ ] **BAP-F088** **Legacy unchecked; verify status:** / M1 — ETC2 / EAC
- [ ] **BAP-F089** **Legacy unchecked; verify status:** / M1 — ASTC
- [ ] **BAP-F090** **Legacy unchecked; verify status:** / M1 — Uncompressed integer and floating-point texture formats
- [ ] **BAP-F091** **Legacy unchecked; verify status:** / M1 — CPU decoding / transcoding fallback where available

#### 8. Materials and shading

- [ ] **BAP-F092** **Legacy unchecked; verify status:** / M5 — MaterialX — .mtlx
- [ ] **BAP-F093** **Legacy unchecked; verify status:** / M5 — Compiled Substance materials — .sbsar
- [ ] **BAP-F094** **Legacy unchecked; verify status:** / M5 — Substance source graphs — .sbs
- [ ] **BAP-F095** **Legacy unchecked; verify status:** / M2 — Wavefront materials — .mtl - **Native supported MTL importer complete under F003; broader material qualification remains open.**
- [ ] **BAP-F096** **Legacy unchecked; verify status:** / M5 — NVIDIA Material Definition Language — .mdl (compatible tooling)
- [ ] **BAP-F097** **Legacy unchecked; verify status:** / M2 — USD material networks
- [ ] **BAP-F098** **Legacy unchecked; verify status:** / M2 — glTF PBR materials and supported extensions - **Native supported glTF PBR importer complete under F001; additional extensions/material semantics remain open.**

#### Audio and Black Echo (M1–M3)

- [ ] **BAP-I001** **Partial scope:** / M1 - Classic RIFF integer PCM WAV import and metadata locally qualified; RF64 remains open. [Evidence](BLACK_ECHO_WAV_IMPORT_2026-12-30.md).
- [ ] **BAP-I002** **Planned:** / M1 - FLAC (.flac): Lossless sample decode and streaming.
- [ ] **BAP-I003** **Planned:** / M1 - Ogg Vorbis (.ogg, .oga): Streaming, looping and seek.
- [ ] **BAP-I004** **Planned:** / M1 - Opus (.opus, .ogg): Container/codec detection, preroll and seek.
- [ ] **BAP-I005** **Planned:** / M2 - MP3 (.mp3): Decode, gapless metadata when present.
- [ ] **BAP-I006** **Planned:** / M2 - AAC in ADTS or MP4 (.aac, .m4a): Optional licensed decoding route.
- [ ] **BAP-I007** **Planned:** / M2 - AIFF/AIFC (.aiff, .aif, .aifc): Endian-aware audio and loop metadata.
- [ ] **BAP-I008** **Planned:** / M2 - Broadcast WAV (.wav): BWF timestamps and channel metadata.
- [ ] **BAP-I009** **Planned:** / M2 - CAF (.caf): Explicit supported PCM and codec profiles.
- [ ] **BAP-I010** **Planned:** / M2 - SOFA (.sofa): HRTF/impulse-response datasets, coordinate and sampling checks.
- [ ] **BAP-I011** **Planned:** / M3 - Standard MIDI (.mid, .midi): Timed events, no assumption of embedded sound.
- [ ] **BAP-I012** **Planned:** / M3 - Tracker modules (.mod, .xm, .s3m, .it): Optional bounded playback; no external executable code.

#### Video, cinematic and frame sequences (M2–M3)

- [ ] **BAP-I013** **Planned:** / M2 - MP4/MOV (.mp4, .mov, .m4v): Explicit codec capability table, A/V sync.
- [ ] **BAP-I014** **Planned:** / M2 - WebM/Matroska (.webm, .mkv): VP8/VP9/AV1 and supported audio combinations.
- [ ] **BAP-I015** **Planned:** / M3 - AVI (.avi): Legacy container with allowlisted codecs.
- [ ] **BAP-I016** **Planned:** / M3 - MPEG transport/program streams (.ts, .m2ts, .mpg, .mpeg): Bounded optional decode.
- [ ] **BAP-I017** **Planned:** / M2 - Image sequences (numbered PNG, EXR, JPEG): Timing, missing-frame policy, color profile.
- [ ] **BAP-I018** **Planned:** / M2 - WebVTT/SubRip (.vtt, .srt): Subtitle timeline and UTF-8.
- [ ] **BAP-I019** **Planned:** / M3 - OpenTimelineIO (.otio, .otioz): Editorial timing and referenced-media mapping.
- [ ] **BAP-I020** **Planned:** / M3 - AAF/EDL (.aaf, .edl): Optional timeline interchange, explicit lossy mapping.

#### 2D, UI, fonts and animation (M1–M3)

- [ ] **BAP-I021** **Planned:** / M1 - TrueType/OpenType (.ttf, .otf, .ttc): Glyph shaping, fallback, licensing.
- [ ] **BAP-I022** **Planned:** / M2 - Web font containers (.woff, .woff2): Validated bounded font decoding.
- [ ] **BAP-I023** **Planned:** / M2 - AngelCode BMFont (.fnt): Bitmap glyph atlas and metrics.
- [ ] **BAP-I024** **Planned:** / M2 - SDF/MSDF atlas metadata (.json + texture): Explicit schema and glyph metrics.
- [ ] **BAP-I025** **Planned:** / M1 - Tiled maps (.tmx, .tsx, .tmj, .tsj): Tile layers, objects and collision properties.
- [ ] **BAP-I026** **Planned:** / M2 - LDtk (.ldtk, .ldtkl): Levels, entities and external layers.
- [ ] **BAP-I027** **Planned:** / M2 - Spine (.json, .skel, .atlas): Version-pinned optional runtime adapter.
- [ ] **BAP-I028** **Planned:** / M2 - DragonBones (.json, .dbbin): Skeleton and atlas profiles.
- [ ] **BAP-I029** **Planned:** / M2 - Lottie (.json, .lottie): Bounded vector animation profile.
- [ ] **BAP-I030** **Planned:** / M3 - Rive (.riv): Optional supported-runtime adapter; state-machine fidelity gate.

#### 3D, game-authoring and asset interchange (M2–M4)

- [ ] **BAP-I031** **Planned:** / M2 - Pixar OpenUSD asset variants: Explicit layer/reference/variant authoring profiles beyond current bounded import; track separately from F004.
- [ ] **BAP-I032** **Planned:** / M3 - USD-derived MaterialX document bundles (.mtlx + textures): Bound material references, preserve graph where supported.
- [ ] **BAP-I033** **Planned:** / M3 - Quake level geometry (.map, .bsp): Only authorized geometry; no executable game logic.
- [ ] **BAP-I034** **Planned:** / M3 - Doom map data (.wad): Explicit map/texture subsets; authorized assets only.
- [ ] **BAP-I035** **Planned:** / M3 - Skeletal retarget maps (versioned JSON): Humanoid bone mapping and unit normalization.
- [ ] **BAP-I036** **Planned:** / M3 - Godot project migration (project.godot, .tscn, .tres, .scn, .res and imported source dependencies): Native supported text-resource profiles; version-pinned Godot editor adapter for binary resources and complex scenes. No script execution on import; pair with E041.
- [ ] **BAP-I037** **Planned:** / M4 - Unity project migration (.unity, .prefab, .asset, .meta, .mat, .anim, .controller, .unitypackage): Preserve GUID/resource references and prefab relationships; version-pinned Unity Editor adapter for supported serialized objects and dependencies. No arbitrary script execution on import; pair with E042.
- [ ] **BAP-I038** **Planned:** / M4 - Unreal project migration (.uproject, .umap, .uasset, .uplugin and authorized source dependencies): Version-pinned Unreal Editor adapter reads supported maps/assets through engine APIs; direct package parsing is a separate optional research lane. No arbitrary Blueprint or plugin execution on import; pair with E043.
- [ ] **BAP-I039** **Planned:** / M3 - Open Flight (.flt): Scene hierarchy and material profile.
- [ ] **BAP-I040** **Planned:** / M3 - AC3D (.ac): Polygon and material subset.

#### Geospatial, scientific and simulation data (M4–M5)

- [ ] **BAP-I041** **Planned:** / M5 - glTF mesh/point-cloud tiles and 3D Tiles (.json, .b3dm, .i3dm, .pnts, .cmpt): Spatial hierarchy, origin precision and bounded streaming.
- [ ] **BAP-I042** **Planned:** / M5 - GeoJSON (.geojson): Coordinate-reference and feature metadata.
- [ ] **BAP-I043** **Planned:** / M5 - KML/KMZ (.kml, .kmz): Bounded geometry and local resources.
- [ ] **BAP-I044** **Planned:** / M5 - Shapefile (.shp, .shx, .dbf, .prj): Multi-file feature/CRS dependency set.
- [ ] **BAP-I045** **Planned:** / M5 - GeoPackage (.gpkg): Read-only feature and tile profiles.
- [ ] **BAP-I046** **Planned:** / M5 - Cesium quantized mesh (.terrain): Tile bounds, seams and coordinate precision.
- [ ] **BAP-I047** **Planned:** / M5 - Cloud Optimized GeoTIFF (.tif, .tiff): Range-aware raster and georeference profile beyond F058.
- [ ] **BAP-I048** **Planned:** / M5 - VTK/VTU/VTP (.vtk, .vtu, .vtp): Explicit structured/unstructured mesh profiles.
- [ ] **BAP-I049** **Planned:** / M5 - NetCDF (.nc): Scientific volume/grid fields, bounded dimensions.
- [ ] **BAP-I050** **Planned:** / M5 - HDF5 (.h5, .hdf5): Explicit scientific datasets; does not imply Alembic HDF5 support.
- [ ] **BAP-I051** **Planned:** / M5 - DICOM/NIfTI (.dcm, .nii, .nii.gz): Authorized visualization data, privacy, spacing/orientation; not clinical certification.
- [ ] **BAP-I052** **Planned:** / M5 - OpenFOAM case data: Authorized mesh/field visualization; no execution of case utilities.

#### Materials, shaders, bundles and localization (M2–M5)

- [ ] **BAP-I053** **Planned:** / M2 - IES photometry (.ies): Photometric units and angular distributions.
- [ ] **BAP-I054** **Planned:** / M2 - EULUMDAT (.ldt): Luminaire distribution and normalization.
- [ ] **BAP-I055** **Planned:** / M2 - Color lookup tables (.cube, .3dl): Color space, domain and interpolation.
- [ ] **BAP-I056** **Planned:** / M2 - ICC profiles (.icc, .icm): Explicit color transforms and invalid-profile refusal.
- [ ] **BAP-I057** **Planned:** / M3 - Shader sources (.hlsl, .glsl, .wgsl, .slang): Trusted authored-source compilation, target and ABI validation; never auto-run embedded code.
- [ ] **BAP-I058** **Planned:** / M3 - SPIR-V (.spv): Target-checked shader module; validation and explicit trusted activation.
- [ ] **BAP-I059** **Planned:** / M3 - Open Shading Language (.osl, .oso): Optional offline graph/bake integration.
- [ ] **BAP-I060** **Planned:** / M2 - Texture atlas manifests (TexturePacker JSON/XML): Regions, rotation, trim and names.
- [ ] **BAP-I061** **Planned:** / M2 - Localization resources (.po, .mo, .xlf, .xliff): Locale, plural and text validation.
- [ ] **BAP-I062** **Planned:** / M2 - Asset bundles (.zip, .tar, .tar.gz): Explicit manifest, bounded extraction and safe relative references; archive format is not asset semantics.

#### Additional game-engine ingestion (M3–M4; owner selected 2026-12-30)

- [ ] **BAP-I063** **Planned:** / M3 - Roblox Studio: Place/model interchange (.rbxl, .rbxlx, .rbxm, .rbxmx), owned local files; map Instances, hierarchy, transforms, terrain and supported properties. Pair with E044.
- [ ] **BAP-I064** **Planned:** / M3 - Open 3D Engine (O3DE): Project source scenes, JSON prefab/entity/component data, source asset manifests and material references through a pinned O3DE adapter. Pair with E045.
- [ ] **BAP-I065** **Planned:** / M4 - CRYENGINE: Authorized Sandbox levels/layers and .cryasset metadata with source geometry, materials and terrain; host-mediated legacy/cooked assets. Pair with E046.
- [ ] **BAP-I066** **Planned:** / M3 - Flax Engine: JSON scene/prefab assets and associated source resources; map Actors, transforms, prefab overrides and supported asset properties. Pair with E047.
- [ ] **BAP-I067** **Planned:** / M3 - Stride: Game Studio scene/prefab and source asset data, including .sdscene; map entities, components and references with a version-specific adapter. Pair with E048.
- [ ] **BAP-I068** **Planned:** / M3 - GameMaker: Project (.yyp), resource metadata (.yy) and compressed project export (.yyz); map rooms, objects, sprites, tilemaps, sequences and supported resource properties. Pair with E049.
- [ ] **BAP-I069** **Planned:** / M3 - Cocos Creator: Version-pinned project scene, prefab, asset and metadata profiles; map Nodes, transforms, components, atlases and 2D/3D assets. Pair with E050.
- [ ] **BAP-I070** **Planned:** / M3 - PlayCanvas: Authorized editable project backup/export ZIP with scene and asset data; map entities, transforms, components, materials and source references. Pair with E051.
- [ ] **BAP-I071** **Planned:** / M3 - Defold: game.project, .collection, .go, atlas, tilemap and related authored resource files; map game-object hierarchy and supported components. Pair with E052.
- [ ] **BAP-I072** **Planned:** / M3 - Construct 3: Local .c3p archive or folder-based project.c3proj and JSON resources; map layouts, object types, layers, sprites, animations and supported event metadata. Pair with E053.

#### Visual novels, web and code-first frameworks (owner selected 2026-12-30)

- [ ] **BAP-I073** **Planned:** / M3 - Bevy: Version-pinned serialized scene and ECS component data; map reflected allowlisted entities, hierarchy, transforms and asset handles, keep custom Rust components as diagnostics. Pair with E054.
- [ ] **BAP-I074** **Planned:** / M3 - GDevelop: Single-file or multifile authored project data; import scenes, external layouts, objects, assets, supported behaviors and inspect event sheets without executing them. Pair with E055.
- [ ] **BAP-I075** **Planned:** / M3 - RPG Maker (MV/MZ): Version-pinned user-owned editable map/database JSON, tilesets, sprites, audio, event and dialogue data; no automatic execution of plugins. Pair with E056.
- [ ] **BAP-I076** **Planned:** / M3 - Ren'Py: Authored .rpy source and project-owned media; parse a declarative subset of dialogue, labels, choices, scene changes and assets, never execute embedded Python during import. Pair with E057.
- [ ] **BAP-I077** **Planned:** / M3 - Panda3D: Native EGG (.egg) and version-pinned BAM (.bam) through official SDK for scene graphs and authored model/animation data; source assets retained. Pair with E058.
- [ ] **BAP-I078** **Planned:** / M3 - Babylon.js: Serialized .babylon/JSON scenes, assets and supported materials, lights, cameras and object hierarchy; explicit versioned component mappings. Pair with E059.
- [ ] **BAP-I079** **Planned:** / M3 - Three.js: Version-pinned Object3D JSON, external assets and supported scene/material/camera metadata; do not evaluate arbitrary JavaScript from imported projects. Pair with E060.
- [ ] **BAP-I080** **Planned:** / M3 - MonoGame: Authored source assets, explicit content project/builder manifest and opt-in runtime snapshot SDK for scene data; no compiled-game or C# project reconstruction promise. Pair with E061.
- [ ] **BAP-I081** **Planned:** / M3 - raylib: Supported source assets and explicit user-authored scene manifests or opt-in C runtime snapshots; no universal raylib scene format or arbitrary C/C++ code import claim. Pair with E062.
- [ ] **BAP-I082** **Planned:** / M3 - libGDX: Owned source assets, explicit scene/atlas manifests and opt-in Java SDK snapshots; map supported model hierarchy, textures, materials and animation; no arbitrary Java code translation. Pair with E063.

#### Core artist interchange

- [ ] **BAP-E001** **Planned:** / P1 - GLB/glTF static meshes, PBR materials and textures.
- [ ] **BAP-E002** **Planned:** / P1 - GLB/glTF skin, morph and animation export.
- [ ] **BAP-E003** **Planned:** / P1 - OBJ/MTL geometry and material dependencies.
- [ ] **BAP-E004** **Planned:** / P2 - FBX rigid meshes and scene hierarchy.
- [ ] **BAP-E005** **Planned:** / P2 - FBX skeletal animation and supported morphs.
- [ ] **BAP-E006** **Planned:** / P2 - USD/USDA editable scene hierarchy.
- [ ] **BAP-E007** **Planned:** / P2 - USDC/USDZ packaged and binary scene interchange.
- [ ] **BAP-E008** **Planned:** / P2 - Alembic Ogawa animated geometry caches.
- [ ] **BAP-E009** **Planned:** / P2 - Blender authoring bridge (GLB/USD round-trip; native .blend writer not promised).
- [ ] **BAP-E010** **Planned:** / P2 - VRM avatar profile and retarget metadata.

#### Geometry, science, CAD and game delivery

- [ ] **BAP-E011** **Planned:** / P2 - PLY mesh and explicit scan schemas.
- [ ] **BAP-E012** **Planned:** / P2 - STL/3MF print mesh profiles with units.
- [ ] **BAP-E013** **Planned:** / P3 - DAE legacy scene interchange.
- [ ] **BAP-E014** **Planned:** / P3 - STEP/IGES via authorized CAD bridge; tessellated mesh is not analytic CAD.
- [ ] **BAP-E015** **Planned:** / P3 - IFC via authorized adapter with explicit entity mapping.
- [ ] **BAP-E016** **Planned:** / P3 - LAS/LAZ/E57 point clouds via optional SDKs.
- [ ] **BAP-E017** **Planned:** / P3 - GeoJSON/KML georeferenced authoring data.
- [ ] **BAP-E018** **Planned:** / P3 - VDB/VOX only for represented volume/voxel semantics.
- [ ] **BAP-E019** **Planned:** / P3 - 3D Tiles and glTF spatial assets.
- [ ] **BAP-E020** **Planned:** / P1 - Cooked Black Engine desktop/browser game packages per verified platform.

#### Images, textures and cinematic output

- [ ] **BAP-E021** **Planned:** / P1 - PNG/JPEG/WebP stills, explicit color/alpha policy.
- [ ] **BAP-E022** **Planned:** / P1 - PNG sprite sheets and atlas manifests.
- [ ] **BAP-E023** **Planned:** / P1 - PNG transparent animation sequences.
- [ ] **BAP-E024** **Planned:** / P2 - EXR/HDR linear floating-point passes.
- [ ] **BAP-E025** **Planned:** / P2 - DDS/KTX2 texture export, mip and compression metadata.
- [ ] **BAP-E026** **Planned:** / P2 - SVG vector scene subset.
- [ ] **BAP-E027** **Planned:** / P2 - GIF animation via optional encoder.
- [ ] **BAP-E028** **Planned:** / P2 - MP4/MOV/WebM cinematic video with A/V timing.
- [ ] **BAP-E029** **Planned:** / P2 - Beauty, depth, normals, object IDs and motion multipass outputs.
- [ ] **BAP-E030** **Planned:** / P3 - OTIO timeline interchange and subtitle export.

#### Audio, data and reusable native assets

- [ ] **BAP-E031** **Planned:** / P1 - WAV PCM offline Black Echo mixdown.
- [ ] **BAP-E032** **Planned:** / P2 - FLAC lossless audio.
- [ ] **BAP-E033** **Planned:** / P2 - Ogg Vorbis/Opus via qualified encoder.
- [ ] **BAP-E034** **Planned:** / P3 - MP3/AAC via optional licensed encoder.
- [ ] **BAP-E035** **Planned:** / P2 - Per-bus/stem WAV or FLAC audio.
- [ ] **BAP-E036** **Planned:** / P2 - Acoustic impulse response export as WAV plus measurement metadata.
- [ ] **BAP-E037** **Planned:** / P2 - Skeletal pose and BVH motion export.
- [ ] **BAP-E038** **Planned:** / P2 - MaterialX and supported PBR material graphs.
- [ ] **BAP-E039** **Planned:** / P1 - Portable .beproject and cooked native asset manifests with dependency reporting (extend existing writers, not a new format claim).
- [ ] **BAP-E040** **Planned:** / P2 - Machine-readable scene and asset inventory JSON/CSV for editor and future MCP.

#### Bidirectional engine project migration (owner direction, 2026-12-30)

- [ ] **BAP-E041** **Planned:** / P1 - Export Black Engine work into a real Godot project: create scenes/resources and project metadata, import asset dependencies through a version-pinned Godot adapter, and open the results in the target editor.
- [ ] **BAP-E042** **Planned:** / P1 - Export Black Engine work into a real Unity project: generate supported scenes, prefabs, materials, animation and resource references through a version-pinned Unity Editor adapter.
- [ ] **BAP-E043** **Planned:** / P1 - Export Black Engine work into a real Unreal project: generate maps, levels, asset packages and supported actors/components through a version-pinned Unreal Editor adapter, with native target project resources usable in the editor.

#### Additional bidirectional engine adapters (owner selected 2026-12-30)

- [ ] **BAP-E044** **Planned:** / P2 - Roblox Studio project export: Generate supported local place/model resources; open in Studio and verify editable Instances, models, materials and terrain where representable. Publishing to Roblox is separate and user-controlled.
- [ ] **BAP-E045** **Planned:** / P2 - Open 3D Engine (O3DE) project export: Generate native O3DE prefab/level and source resource dependencies, validate Asset Processor outputs and editor-open.
- [ ] **BAP-E046** **Planned:** / P3 - CRYENGINE project export: Create supported Sandbox levels, layer and asset metadata via a qualified editor adapter; check reference integrity and source asset processing.
- [ ] **BAP-E047** **Planned:** / P2 - Flax Engine project export: Generate editable Flax scene and prefab assets via a pinned editor adapter; preserve actor hierarchy and supported overrides.
- [ ] **BAP-E048** **Planned:** / P2 - Stride project export: Generate editable Stride scenes/prefabs and supported resources; open the game project in Game Studio and validate entities/components.
- [ ] **BAP-E049** **Planned:** / P2 - GameMaker project export: Create GameMaker project and resource files for supported 2D content, validate project health and open native rooms; GML behavior translation tracked separately.
- [ ] **BAP-E050** **Planned:** / P2 - Cocos Creator project export: Generate editable Cocos project scenes, prefabs and assets via editor adapter; validate dependencies and supported 2D/3D node layout.
- [ ] **BAP-E051** **Planned:** / P2 - PlayCanvas project export: Generate supported editable project backup or create project data via authorized Editor APIs, validate project reimport without automatically publishing or uploading private content.
- [ ] **BAP-E052** **Planned:** / P2 - Defold project export: Generate editable Defold project/collection/game-object resources and atlases; validate in editor, keeping Lua and project-specific behavior as separate translation work.
- [ ] **BAP-E053** **Planned:** / P2 - Construct 3 project export: Generate editable Construct project and supported layout/object resources; open in target editor, preserve unsupported event sheets and add-ons as diagnostics rather than inventing semantics.

#### Additional visual novel, web and SDK export targets (owner selected 2026-12-30)

- [ ] **BAP-E054** **Planned:** / P2 - Bevy scene/project export: Export scene serialization and asset manifest for a version-pinned Rust sample; verify entity hierarchy, supported components and assets through Bevy's scene loader.
- [ ] **BAP-E055** **Planned:** / P2 - GDevelop scene/project export: Create editable project scenes and objects, resources and equivalent supported events; validate in GDevelop, report unmapped extensions and actions.
- [ ] **BAP-E056** **Planned:** / P2 - RPG Maker (MV/MZ) scene/project export: Generate compatible editable project maps, tilesets, database and supported events, verify in target editor and report gaps in battle systems, plugins and behavior.
- [ ] **BAP-E057** **Planned:** / P2 - Ren'Py scene/project export: Generate editable .rpy source and assets for supported visual-novel features; validate in Ren'Py and preserve unmapped Python, screens and custom displayables as diagnostics.
- [ ] **BAP-E058** **Planned:** / P2 - Panda3D scene/project export: Export supported EGG scene/model data and optionally generate BAM via pinned tools, open in Panda3D and compare hierarchy/materials/animation where supported.
- [ ] **BAP-E059** **Planned:** / P2 - Babylon.js scene/project export: Generate serialized editable scenes and standard asset dependencies plus a local JavaScript/TypeScript loader sample; confirm target load and preserve unsupported extensions as diagnostics.
- [ ] **BAP-E060** **Planned:** / P2 - Three.js scene/project export: Generate ObjectLoader-compatible scene JSON, standard assets and a local loader sample; verify scene graph and supported render semantics, not arbitrary application code.
- [ ] **BAP-E061** **Planned:** / P2 - MonoGame framework SDK export: Provide C# scene/content SDK, content pipeline importer/processor and example project consuming portable assets and neutral scene metadata; validate loading through pinned build/runtime.
- [ ] **BAP-E062** **Planned:** / P2 - raylib framework SDK export: Provide C/C++ scene/asset loader SDK and example project using raylib's verified resource APIs, preserving source assets and neutral metadata; test real runtime loading.
- [ ] **BAP-E063** **Planned:** / P2 - libGDX framework SDK export: Provide Java asset-manager/scene adapter and example Gradle project, export standard assets and portable manifest; verify real framework loading.

### Universal platform

Source: [BLACK_ENGINE_UNIVERSAL_ROADMAP.md](BLACK_ENGINE_UNIVERSAL_ROADMAP.md).

#### Universal architecture (12 tasks)

- [ ] **UNI-ARC-001** **Legacy unchecked; verify status:** Audit existing RHI implementations and actual feature coverage.
- [ ] **UNI-ARC-002** **Legacy unchecked; verify status:** Define stable platform lifecycle and ownership contracts.
- [ ] **UNI-ARC-003** **Legacy unchecked; verify status:** Separate graphics device from window and presentation interfaces.
- [ ] **UNI-ARC-004** **Legacy unchecked; verify status:** Define capability negotiation and feature tiers.
- [ ] **UNI-ARC-005** **Legacy unchecked; verify status:** Define portable shader IR and reflection contracts.
- [ ] **UNI-ARC-006** **Legacy unchecked; verify status:** Define resource format and synchronization translation rules.
- [ ] **UNI-ARC-007** **Legacy unchecked; verify status:** Implement backend registry and explicit runtime selection.
- [ ] **UNI-ARC-008** **Legacy unchecked; verify status:** Define portable input/audio/storage/network services.
- [ ] **UNI-ARC-009** **Legacy unchecked; verify status:** Define x86, x64, ARM32, ARM64 and RISC-V build matrix.
- [ ] **UNI-ARC-010** **Legacy unchecked; verify status:** Define memory budgets and device-loss recovery.
- [ ] **UNI-ARC-011** **Legacy unchecked; verify status:** Define plugin ABI and optional dependency policy.
- [ ] **UNI-ARC-012** **Legacy unchecked; verify status:** Build conformance fixtures shared by every backend.

#### Graphics API qualification (48 tasks)

- [ ] **UNI-RHI-001** **Legacy unchecked; verify status:** Vulkan: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-002** **Legacy unchecked; verify status:** Vulkan: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-003** **Legacy unchecked; verify status:** Vulkan: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-004** **Legacy unchecked; verify status:** Direct3D 12: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-005** **Legacy unchecked; verify status:** Direct3D 12: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-006** **Legacy unchecked; verify status:** Direct3D 12: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-007** **Legacy unchecked; verify status:** Direct3D 11: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-008** **Legacy unchecked; verify status:** Direct3D 11: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-009** **Legacy unchecked; verify status:** Direct3D 11: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-010** **Legacy unchecked; verify status:** Direct3D 10: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-011** **Legacy unchecked; verify status:** Direct3D 10: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-012** **Legacy unchecked; verify status:** Direct3D 10: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-013** **Legacy unchecked; verify status:** Direct3D 9: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-014** **Legacy unchecked; verify status:** Direct3D 9: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-015** **Legacy unchecked; verify status:** Direct3D 9: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-016** **Legacy unchecked; verify status:** OpenGL 4.x: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-017** **Legacy unchecked; verify status:** OpenGL 4.x: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-018** **Legacy unchecked; verify status:** OpenGL 4.x: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-019** **Legacy unchecked; verify status:** Legacy OpenGL: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-020** **Legacy unchecked; verify status:** Legacy OpenGL: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-021** **Legacy unchecked; verify status:** Legacy OpenGL: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-022** **Legacy unchecked; verify status:** OpenGL ES: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-023** **Legacy unchecked; verify status:** OpenGL ES: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-024** **Legacy unchecked; verify status:** OpenGL ES: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-025** **Legacy unchecked; verify status:** Metal (Apple deferred): inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-026** **Legacy unchecked; verify status:** Metal (Apple deferred): implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-027** **Legacy unchecked; verify status:** Metal (Apple deferred): qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-028** **Legacy unchecked; verify status:** WebGPU: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-029** **Legacy unchecked; verify status:** WebGPU: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-030** **Legacy unchecked; verify status:** WebGPU: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-031** **Legacy unchecked; verify status:** WebGL 2: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-032** **Legacy unchecked; verify status:** WebGL 2: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-033** **Legacy unchecked; verify status:** WebGL 2: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-034** **Legacy unchecked; verify status:** WebGL 1: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-035** **Legacy unchecked; verify status:** WebGL 1: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-036** **Legacy unchecked; verify status:** WebGL 1: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-037** **Legacy unchecked; verify status:** DirectDraw: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-038** **Legacy unchecked; verify status:** DirectDraw: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-039** **Legacy unchecked; verify status:** DirectDraw: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-040** **Legacy unchecked; verify status:** Glide: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-041** **Legacy unchecked; verify status:** Glide: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-042** **Legacy unchecked; verify status:** Glide: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-043** **Legacy unchecked; verify status:** Software rasterizer: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-044** **Legacy unchecked; verify status:** Software rasterizer: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-045** **Legacy unchecked; verify status:** Software rasterizer: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-046** **Legacy unchecked; verify status:** Vulkan SC (specialized qualification required): inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-047** **Legacy unchecked; verify status:** Vulkan SC (specialized qualification required): implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-048** **Legacy unchecked; verify status:** Vulkan SC (specialized qualification required): qualify presentation/offscreen output, fallback tier and reference scene.

#### Windowing and display (36 tasks)

- [ ] **UNI-WIN-001** **Legacy unchecked; verify status:** Win32: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-002** **Legacy unchecked; verify status:** Win32: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-003** **Legacy unchecked; verify status:** Wayland: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-004** **Legacy unchecked; verify status:** Wayland: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-005** **Legacy unchecked; verify status:** X11 / Xlib: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-006** **Legacy unchecked; verify status:** X11 / Xlib: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-007** **Legacy unchecked; verify status:** X11 / XCB: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-008** **Legacy unchecked; verify status:** X11 / XCB: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-009** **Legacy unchecked; verify status:** Cocoa / AppKit (Apple deferred): define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-010** **Legacy unchecked; verify status:** Cocoa / AppKit (Apple deferred): implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-011** **Legacy unchecked; verify status:** UIKit (Apple deferred): define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-012** **Legacy unchecked; verify status:** UIKit (Apple deferred): implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-013** **Legacy unchecked; verify status:** Android NativeWindow: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-014** **Legacy unchecked; verify status:** Android NativeWindow: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-015** **Legacy unchecked; verify status:** HTML Canvas / DOM: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-016** **Legacy unchecked; verify status:** HTML Canvas / DOM: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-017** **Legacy unchecked; verify status:** DRM / KMS / GBM: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-018** **Legacy unchecked; verify status:** DRM / KMS / GBM: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-019** **Legacy unchecked; verify status:** DirectFB: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-020** **Legacy unchecked; verify status:** DirectFB: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-021** **Legacy unchecked; verify status:** QNX Screen: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-022** **Legacy unchecked; verify status:** QNX Screen: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-023** **Legacy unchecked; verify status:** HarmonyOS NativeWindow: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-024** **Legacy unchecked; verify status:** HarmonyOS NativeWindow: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-025** **Legacy unchecked; verify status:** Fuchsia Scenic / Flatland: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-026** **Legacy unchecked; verify status:** Fuchsia Scenic / Flatland: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-027** **Legacy unchecked; verify status:** Haiku Application Kit: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-028** **Legacy unchecked; verify status:** Haiku Application Kit: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-029** **Legacy unchecked; verify status:** Mir via Wayland compatibility: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-030** **Legacy unchecked; verify status:** Mir via Wayland compatibility: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-031** **Legacy unchecked; verify status:** CoreWindow / WinUI (separate integration paths): define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-032** **Legacy unchecked; verify status:** CoreWindow / WinUI (separate integration paths): implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-033** **Legacy unchecked; verify status:** Linux framebuffer: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-034** **Legacy unchecked; verify status:** Linux framebuffer: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-035** **Legacy unchecked; verify status:** Headless: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-036** **Legacy unchecked; verify status:** Headless: implement or qualify native adapter, input, resize, teardown and smoke test.

#### Console and handheld (21 tasks)

- [ ] **UNI-CON-001** **Legacy unchecked; verify status:** Xbox Series X/S: verify legitimate SDK/access, hardware and distribution prerequisites.
- [ ] **UNI-CON-002** **Legacy unchecked; verify status:** Xbox Series X/S: implement platform lifecycle, graphics, controller and storage adapter when prerequisites met.
- [ ] **UNI-CON-003** **Legacy unchecked; verify status:** Xbox Series X/S: qualify packaged game, suspend/resume, performance and platform compliance.
- [ ] **UNI-CON-004** **Legacy unchecked; verify status:** Xbox One: verify legitimate SDK/access, hardware and distribution prerequisites.
- [ ] **UNI-CON-005** **Legacy unchecked; verify status:** Xbox One: implement platform lifecycle, graphics, controller and storage adapter when prerequisites met.
- [ ] **UNI-CON-006** **Legacy unchecked; verify status:** Xbox One: qualify packaged game, suspend/resume, performance and platform compliance.
- [ ] **UNI-CON-007** **Legacy unchecked; verify status:** PlayStation 5: verify legitimate SDK/access, hardware and distribution prerequisites.
- [ ] **UNI-CON-008** **Legacy unchecked; verify status:** PlayStation 5: implement platform lifecycle, graphics, controller and storage adapter when prerequisites met.
- [ ] **UNI-CON-009** **Legacy unchecked; verify status:** PlayStation 5: qualify packaged game, suspend/resume, performance and platform compliance.
- [ ] **UNI-CON-010** **Legacy unchecked; verify status:** PlayStation 4: verify legitimate SDK/access, hardware and distribution prerequisites.
- [ ] **UNI-CON-011** **Legacy unchecked; verify status:** PlayStation 4: implement platform lifecycle, graphics, controller and storage adapter when prerequisites met.
- [ ] **UNI-CON-012** **Legacy unchecked; verify status:** PlayStation 4: qualify packaged game, suspend/resume, performance and platform compliance.
- [ ] **UNI-CON-013** **Legacy unchecked; verify status:** Nintendo Switch: verify legitimate SDK/access, hardware and distribution prerequisites.
- [ ] **UNI-CON-014** **Legacy unchecked; verify status:** Nintendo Switch: implement platform lifecycle, graphics, controller and storage adapter when prerequisites met.
- [ ] **UNI-CON-015** **Legacy unchecked; verify status:** Nintendo Switch: qualify packaged game, suspend/resume, performance and platform compliance.
- [ ] **UNI-CON-016** **Legacy unchecked; verify status:** Nintendo Switch 2: verify legitimate SDK/access, hardware and distribution prerequisites.
- [ ] **UNI-CON-017** **Legacy unchecked; verify status:** Nintendo Switch 2: implement platform lifecycle, graphics, controller and storage adapter when prerequisites met.
- [ ] **UNI-CON-018** **Legacy unchecked; verify status:** Nintendo Switch 2: qualify packaged game, suspend/resume, performance and platform compliance.
- [ ] **UNI-CON-019** **Legacy unchecked; verify status:** Steam Deck: verify legitimate SDK/access, hardware and distribution prerequisites.
- [ ] **UNI-CON-020** **Legacy unchecked; verify status:** Steam Deck: implement platform lifecycle, graphics, controller and storage adapter when prerequisites met.
- [ ] **UNI-CON-021** **Legacy unchecked; verify status:** Steam Deck: qualify packaged game, suspend/resume, performance and platform compliance.

#### Compatibility and integrations (26 tasks)

- [ ] **UNI-INT-001** **Legacy unchecked; verify status:** MoltenVK (Apple deferred): document role, supported combinations, license and version policy.
- [ ] **UNI-INT-002** **Legacy unchecked; verify status:** MoltenVK (Apple deferred): optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-003** **Legacy unchecked; verify status:** DXVK: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-004** **Legacy unchecked; verify status:** DXVK: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-005** **Legacy unchecked; verify status:** VKD3D-Proton: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-006** **Legacy unchecked; verify status:** VKD3D-Proton: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-007** **Legacy unchecked; verify status:** ANGLE: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-008** **Legacy unchecked; verify status:** ANGLE: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-009** **Legacy unchecked; verify status:** Zink: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-010** **Legacy unchecked; verify status:** Zink: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-011** **Legacy unchecked; verify status:** Lavapipe: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-012** **Legacy unchecked; verify status:** Lavapipe: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-013** **Legacy unchecked; verify status:** SwiftShader: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-014** **Legacy unchecked; verify status:** SwiftShader: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-015** **Legacy unchecked; verify status:** OpenXR: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-016** **Legacy unchecked; verify status:** OpenXR: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-017** **Legacy unchecked; verify status:** EGL: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-018** **Legacy unchecked; verify status:** EGL: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-019** **Legacy unchecked; verify status:** WGL: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-020** **Legacy unchecked; verify status:** WGL: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-021** **Legacy unchecked; verify status:** GLX: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-022** **Legacy unchecked; verify status:** GLX: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-023** **Legacy unchecked; verify status:** SDL3: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-024** **Legacy unchecked; verify status:** SDL3: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-025** **Legacy unchecked; verify status:** GLFW: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-026** **Legacy unchecked; verify status:** GLFW: optional integration and bounded compatibility smoke tests.

#### Mobile and web (16 tasks)

- [ ] **UNI-MOB-001** **Legacy unchecked; verify status:** Android ARM64 NDK toolchain and APK.
- [ ] **UNI-MOB-002** **Legacy unchecked; verify status:** Android ARM32 optional legacy feasibility.
- [ ] **UNI-MOB-003** **Legacy unchecked; verify status:** Android lifecycle, rotation and surface recreation.
- [ ] **UNI-MOB-004** **Legacy unchecked; verify status:** Android touch, multitouch, sensors and controller.
- [ ] **UNI-MOB-005** **Legacy unchecked; verify status:** Android storage permissions and audio focus.
- [ ] **UNI-MOB-006** **Legacy unchecked; verify status:** Android Vulkan and GLES fallback.
- [ ] **UNI-MOB-007** **Legacy unchecked; verify status:** Android thermal, battery and memory budgets.
- [ ] **UNI-MOB-008** **Legacy unchecked; verify status:** Android low/mid/high hardware qualification.
- [ ] **UNI-MOB-009** **Legacy unchecked; verify status:** HarmonyOS SDK and device access feasibility.
- [ ] **UNI-MOB-010** **Legacy unchecked; verify status:** WebAssembly toolchain and browser lifecycle.
- [ ] **UNI-MOB-011** **Legacy unchecked; verify status:** WebGPU asynchronous initialization and loss recovery.
- [ ] **UNI-MOB-012** **Legacy unchecked; verify status:** WebGL shader and texture limits.
- [ ] **UNI-MOB-013** **Legacy unchecked; verify status:** Browser input, audio activation and storage.
- [ ] **UNI-MOB-014** **Legacy unchecked; verify status:** Web asset streaming and memory budgets.
- [ ] **UNI-MOB-015** **Legacy unchecked; verify status:** Browser packaging and offline cache.
- [ ] **UNI-MOB-016** **Legacy unchecked; verify status:** Chrome, Firefox and other supported browser test matrix.

#### XR and immersive (12 tasks)

- [ ] **UNI-XR-001** **Legacy unchecked; verify status:** OpenXR loader and runtime discovery.
- [ ] **UNI-XR-002** **Legacy unchecked; verify status:** OpenXR instance/session lifecycle.
- [ ] **UNI-XR-003** **Legacy unchecked; verify status:** Vulkan and D3D graphics bindings.
- [ ] **UNI-XR-004** **Legacy unchecked; verify status:** Android standalone headset packaging.
- [ ] **UNI-XR-005** **Legacy unchecked; verify status:** Stereo swapchains and per-eye rendering.
- [ ] **UNI-XR-006** **Legacy unchecked; verify status:** Head and controller tracking.
- [ ] **UNI-XR-007** **Legacy unchecked; verify status:** Action bindings and haptics.
- [ ] **UNI-XR-008** **Legacy unchecked; verify status:** Reference spaces and recentering.
- [ ] **UNI-XR-009** **Legacy unchecked; verify status:** Frame timing and predicted poses.
- [ ] **UNI-XR-010** **Legacy unchecked; verify status:** Multiview and foveation capability gates.
- [ ] **UNI-XR-011** **Legacy unchecked; verify status:** Comfort settings and accessibility.
- [ ] **UNI-XR-012** **Legacy unchecked; verify status:** PC VR and standalone headset qualification.

#### Device classes and runtime (16 tasks)

- [ ] **UNI-DEV-001** **Legacy unchecked; verify status:** Windows desktop and laptop x64.
- [ ] **UNI-DEV-002** **Legacy unchecked; verify status:** Windows ARM64 feasibility.
- [ ] **UNI-DEV-003** **Legacy unchecked; verify status:** Linux desktop and laptop x64.
- [ ] **UNI-DEV-004** **Legacy unchecked; verify status:** Linux ARM64 and single-board computers.
- [ ] **UNI-DEV-005** **Legacy unchecked; verify status:** BSD desktop feasibility.
- [ ] **UNI-DEV-006** **Legacy unchecked; verify status:** Steam Deck and Linux handheld controls.
- [ ] **UNI-DEV-007** **Legacy unchecked; verify status:** Windows handheld controls and power profiles.
- [ ] **UNI-DEV-008** **Legacy unchecked; verify status:** Android phones and tablets.
- [ ] **UNI-DEV-009** **Legacy unchecked; verify status:** Android TV and game controllers.
- [ ] **UNI-DEV-010** **Legacy unchecked; verify status:** Embedded kiosk and direct display.
- [ ] **UNI-DEV-011** **Legacy unchecked; verify status:** Headless servers and cloud rendering.
- [ ] **UNI-DEV-012** **Legacy unchecked; verify status:** Low-memory and integrated GPU profiles.
- [ ] **UNI-DEV-013** **Legacy unchecked; verify status:** Legacy PC and retro hardware profiles.
- [ ] **UNI-DEV-014** **Legacy unchecked; verify status:** RISC-V embedded feasibility.
- [ ] **UNI-DEV-015** **Legacy unchecked; verify status:** Touch, keyboard, mouse, gamepad and accessibility mapping.
- [ ] **UNI-DEV-016** **Legacy unchecked; verify status:** Portable save data and cross-device asset compatibility.

#### Renderer portability (16 tasks)

- [ ] **UNI-REN-001** **Legacy unchecked; verify status:** Tier 0 CPU reference and basic 2D.
- [ ] **UNI-REN-002** **Legacy unchecked; verify status:** Tier 1 legacy fixed-function or minimal shader rendering.
- [ ] **UNI-REN-003** **Legacy unchecked; verify status:** Tier 2 programmable forward lighting.
- [ ] **UNI-REN-004** **Legacy unchecked; verify status:** Tier 3 modern compute and deferred rendering.
- [ ] **UNI-REN-005** **Legacy unchecked; verify status:** Tier 4 advanced GPU-driven geometry and lighting.
- [ ] **UNI-REN-006** **Legacy unchecked; verify status:** Black Mesh CPU fallback and conventional mesh path.
- [ ] **UNI-REN-007** **Legacy unchecked; verify status:** Black Mesh compute and indirect feature gating.
- [ ] **UNI-REN-008** **Legacy unchecked; verify status:** Black Horizon baked/forward fallback.
- [ ] **UNI-REN-009** **Legacy unchecked; verify status:** Black Horizon advanced GI capability gating.
- [ ] **UNI-REN-010** **Legacy unchecked; verify status:** Shader compilation and reflection across targets.
- [ ] **UNI-REN-011** **Legacy unchecked; verify status:** Texture compression and transcoding by device.
- [ ] **UNI-REN-012** **Legacy unchecked; verify status:** HDR and color-space negotiation.
- [ ] **UNI-REN-013** **Legacy unchecked; verify status:** Depth, clip-space and coordinate convention tests.
- [ ] **UNI-REN-014** **Legacy unchecked; verify status:** Frame graph barriers and queue portability.
- [ ] **UNI-REN-015** **Legacy unchecked; verify status:** Deterministic visual reference captures.
- [ ] **UNI-REN-016** **Legacy unchecked; verify status:** Asset pipeline platform variants.

#### Qualification and release (18 tasks)

- [ ] **UNI-QA-001** **Legacy unchecked; verify status:** Maintain Windows native renderer regression gates.
- [ ] **UNI-QA-002** **Legacy unchecked; verify status:** Finish existing LNX-001–064 before claiming Linux parity.
- [ ] **UNI-QA-003** **Legacy unchecked; verify status:** CI matrix for GCC Clang MSVC and cross toolchains.
- [ ] **UNI-QA-004** **Legacy unchecked; verify status:** Software Vulkan and headless tests.
- [ ] **UNI-QA-005** **Legacy unchecked; verify status:** Xvfb and Weston native surface tests.
- [ ] **UNI-QA-006** **Legacy unchecked; verify status:** Android emulator and physical device tests.
- [ ] **UNI-QA-007** **Legacy unchecked; verify status:** Browser automated smoke tests.
- [ ] **UNI-QA-008** **Legacy unchecked; verify status:** Backend conformance and negative tests.
- [ ] **UNI-QA-009** **Legacy unchecked; verify status:** GPU vendor and driver matrix.
- [ ] **UNI-QA-010** **Legacy unchecked; verify status:** Legacy hardware or emulator evidence distinguished.
- [ ] **UNI-QA-011** **Legacy unchecked; verify status:** Bounded thermal and performance checks.
- [ ] **UNI-QA-012** **Legacy unchecked; verify status:** Sanitizers and resource leak checks.
- [ ] **UNI-QA-013** **Legacy unchecked; verify status:** Packaging and install/uninstall checks.
- [ ] **UNI-QA-014** **Legacy unchecked; verify status:** Dependency license and redistribution review.
- [ ] **UNI-QA-015** **Legacy unchecked; verify status:** Reproducible build provenance and checksums.
- [ ] **UNI-QA-016** **Legacy unchecked; verify status:** Document supported API/OS/device combinations.
- [ ] **UNI-QA-017** **Legacy unchecked; verify status:** Require physical device evidence for hardware claims.
- [ ] **UNI-QA-018** **Legacy unchecked; verify status:** Require explicit approval before public release.

### Future systems

Source: [BLACK_ENGINE_FUTURE_SYSTEMS_ROADMAP.md](BLACK_ENGINE_FUTURE_SYSTEMS_ROADMAP.md).

#### Black Studio shared editor and console/mobile authoring (30 tasks)

- [ ] **FUT-STU-001** **Legacy unchecked; verify status:** Separate editor document model from UI and renderer.
- [ ] **FUT-STU-002** **Legacy unchecked; verify status:** Version scene schema and stable entity identifiers.
- [ ] **FUT-STU-003** **Legacy unchecked; verify status:** Transactional command bus and undo/redo.
- [ ] **FUT-STU-004** **Legacy unchecked; verify status:** Asset database and dependency graph.
- [ ] **FUT-STU-005** **Legacy unchecked; verify status:** Crash recovery and autosave.
- [ ] **FUT-STU-006** **Legacy unchecked; verify status:** Portable project format and migrations.
- [ ] **FUT-STU-007** **Legacy unchecked; verify status:** Scene hierarchy and inspector.
- [ ] **FUT-STU-008** **Legacy unchecked; verify status:** Transform gizmos and snapping.
- [ ] **FUT-STU-009** **Legacy unchecked; verify status:** Material and lighting editor.
- [ ] **FUT-STU-010** **Legacy unchecked; verify status:** Terrain and procedural editing.
- [ ] **FUT-STU-011** **Legacy unchecked; verify status:** Animation timeline and cinematic camera.
- [ ] **FUT-STU-012** **Legacy unchecked; verify status:** Visual scripting graph.
- [ ] **FUT-STU-013** **Legacy unchecked; verify status:** Sandboxed interpreted scripting with quotas.
- [ ] **FUT-STU-014** **Legacy unchecked; verify status:** Play-in-editor and resettable simulation.
- [ ] **FUT-STU-015** **Legacy unchecked; verify status:** Portable editor UI layout and accessibility.
- [ ] **FUT-STU-016** **Legacy unchecked; verify status:** Controller-first focus navigation.
- [ ] **FUT-STU-017** **Legacy unchecked; verify status:** Keyboard/mouse and virtual keyboard input.
- [ ] **FUT-STU-018** **Legacy unchecked; verify status:** TV safe-area and readable typography.
- [ ] **FUT-STU-019** **Legacy unchecked; verify status:** Touch-first mobile editor layout.
- [ ] **FUT-STU-020** **Legacy unchecked; verify status:** Offline project editing and import/export.
- [ ] **FUT-STU-021** **Legacy unchecked; verify status:** Console-hosted project creation without PC.
- [ ] **FUT-STU-022** **Legacy unchecked; verify status:** Xbox Developer Mode feasibility and resource limits.
- [ ] **FUT-STU-023** **Legacy unchecked; verify status:** PlayStation editor feasibility gated by authorized SDK.
- [ ] **FUT-STU-024** **Legacy unchecked; verify status:** Nintendo editor feasibility gated by authorized SDK.
- [ ] **FUT-STU-025** **Legacy unchecked; verify status:** Steam Deck native editor qualification.
- [ ] **FUT-STU-026** **Legacy unchecked; verify status:** Separate in-editor playable projects from standalone publishing.
- [ ] **FUT-STU-027** **Legacy unchecked; verify status:** Console storage and suspend/resume.
- [ ] **FUT-STU-028** **Legacy unchecked; verify status:** Platform policy review for user-created scripts and content.
- [ ] **FUT-STU-029** **Legacy unchecked; verify status:** Shared desktop/mobile/console editor conformance.
- [ ] **FUT-STU-030** **Legacy unchecked; verify status:** Volunteer real-device editor acceptance.

#### Black Studio VR immersive authoring (30 tasks)

- [ ] **FUT-VR-001** **Legacy unchecked; verify status:** Shared editor command bus XR adapter.
- [ ] **FUT-VR-002** **Legacy unchecked; verify status:** OpenXR session and action lifecycle.
- [ ] **FUT-VR-003** **Legacy unchecked; verify status:** Simulated head and hand poses.
- [ ] **FUT-VR-004** **Legacy unchecked; verify status:** Stereo desktop preview.
- [ ] **FUT-VR-005** **Legacy unchecked; verify status:** Ray and direct-grab selection.
- [ ] **FUT-VR-006** **Legacy unchecked; verify status:** Two-hand translation rotation and scaling.
- [ ] **FUT-VR-007** **Legacy unchecked; verify status:** World-scale miniature God Mode.
- [ ] **FUT-VR-008** **Legacy unchecked; verify status:** Human-scale walkthrough editing.
- [ ] **FUT-VR-009** **Legacy unchecked; verify status:** Precision object enlargement mode.
- [ ] **FUT-VR-010** **Legacy unchecked; verify status:** Terrain sculpting brushes.
- [ ] **FUT-VR-011** **Legacy unchecked; verify status:** Mesh sculpting and geometry editing.
- [ ] **FUT-VR-012** **Legacy unchecked; verify status:** Spatial material painting.
- [ ] **FUT-VR-013** **Legacy unchecked; verify status:** Lighting placement and live preview.
- [ ] **FUT-VR-014** **Legacy unchecked; verify status:** Architecture construction and snapping.
- [ ] **FUT-VR-015** **Legacy unchecked; verify status:** Spatial audio source placement.
- [ ] **FUT-VR-016** **Legacy unchecked; verify status:** Character skeleton manipulation.
- [ ] **FUT-VR-017** **Legacy unchecked; verify status:** Animation keyframe editing.
- [ ] **FUT-VR-018** **Legacy unchecked; verify status:** Virtual camera and cinematic recording.
- [ ] **FUT-VR-019** **Legacy unchecked; verify status:** Floating inspector and asset browser.
- [ ] **FUT-VR-020** **Legacy unchecked; verify status:** Spatial visual scripting nodes.
- [ ] **FUT-VR-021** **Legacy unchecked; verify status:** VR play/edit transition.
- [ ] **FUT-VR-022** **Legacy unchecked; verify status:** Teleport and snap-turn comfort.
- [ ] **FUT-VR-023** **Legacy unchecked; verify status:** Seated and standing accessibility.
- [ ] **FUT-VR-024** **Legacy unchecked; verify status:** Hand tracking optional capability.
- [ ] **FUT-VR-025** **Legacy unchecked; verify status:** Controller haptics and input remapping.
- [ ] **FUT-VR-026** **Legacy unchecked; verify status:** Tracking loss and recenter recovery.
- [ ] **FUT-VR-027** **Legacy unchecked; verify status:** Stereo performance and frame pacing.
- [ ] **FUT-VR-028** **Legacy unchecked; verify status:** Multiplayer immersive editing integration.
- [ ] **FUT-VR-029** **Legacy unchecked; verify status:** PC VR hardware acceptance.
- [ ] **FUT-VR-030** **Legacy unchecked; verify status:** Standalone Android headset acceptance.

#### Black Compute distributed processing (42 tasks)

- [ ] **FUT-CMP-001** **Legacy unchecked; verify status:** Inventory Ubuntu CPU RAM disk network and existing service load before deployment.
- [ ] **FUT-CMP-002** **Legacy unchecked; verify status:** Define isolated unprivileged worker account and workspace.
- [ ] **FUT-CMP-003** **Legacy unchecked; verify status:** Pin compiler CMake and dependency versions.
- [ ] **FUT-CMP-004** **Legacy unchecked; verify status:** Create reproducible Linux CPU build worker.
- [ ] **FUT-CMP-005** **Legacy unchecked; verify status:** Configure bounded parallelism and memory budgets.
- [ ] **FUT-CMP-006** **Legacy unchecked; verify status:** Implement authenticated job submission.
- [ ] **FUT-CMP-007** **Legacy unchecked; verify status:** Use encrypted transport and scoped credentials.
- [ ] **FUT-CMP-008** **Legacy unchecked; verify status:** Define versioned job manifest and capability advertisement.
- [ ] **FUT-CMP-009** **Legacy unchecked; verify status:** Implement queue scheduler and worker heartbeat.
- [ ] **FUT-CMP-010** **Legacy unchecked; verify status:** Implement cancellation timeout and retry policy.
- [ ] **FUT-CMP-011** **Legacy unchecked; verify status:** Enforce CPU RAM disk and concurrency limits.
- [ ] **FUT-CMP-012** **Legacy unchecked; verify status:** Restrict jobs to approved task types and isolated execution.
- [ ] **FUT-CMP-013** **Legacy unchecked; verify status:** Content-addressed artifact and input storage.
- [ ] **FUT-CMP-014** **Legacy unchecked; verify status:** Validate artifact hashes and provenance.
- [ ] **FUT-CMP-015** **Legacy unchecked; verify status:** Collect logs and test reports.
- [ ] **FUT-CMP-016** **Legacy unchecked; verify status:** Implement compilation and incremental cache jobs.
- [ ] **FUT-CMP-017** **Legacy unchecked; verify status:** Implement shader compilation jobs.
- [ ] **FUT-CMP-018** **Legacy unchecked; verify status:** Implement unit and conformance test jobs.
- [ ] **FUT-CMP-019** **Legacy unchecked; verify status:** Implement Android and WASM cross-build jobs.
- [ ] **FUT-CMP-020** **Legacy unchecked; verify status:** Implement asset conversion jobs.
- [ ] **FUT-CMP-021** **Legacy unchecked; verify status:** Implement texture compression jobs.
- [ ] **FUT-CMP-022** **Legacy unchecked; verify status:** Implement Black Mesh cluster generation jobs.
- [ ] **FUT-CMP-023** **Legacy unchecked; verify status:** Implement procedural terrain jobs.
- [ ] **FUT-CMP-024** **Legacy unchecked; verify status:** Implement deterministic physics batch jobs.
- [ ] **FUT-CMP-025** **Legacy unchecked; verify status:** Evaluate CPU ray tracing and Embree licensing.
- [ ] **FUT-CMP-026** **Legacy unchecked; verify status:** Implement CPU light baking tiles.
- [ ] **FUT-CMP-027** **Legacy unchecked; verify status:** Implement offline cinematic frame jobs.
- [ ] **FUT-CMP-028** **Legacy unchecked; verify status:** Implement Mesa Lavapipe Vulkan correctness worker.
- [ ] **FUT-CMP-029** **Legacy unchecked; verify status:** Implement LLVMpipe and OSMesa OpenGL correctness worker.
- [ ] **FUT-CMP-030** **Legacy unchecked; verify status:** Evaluate SwiftShader optional worker.
- [ ] **FUT-CMP-031** **Legacy unchecked; verify status:** Implement screenshot comparison and visual validation.
- [ ] **FUT-CMP-032** **Legacy unchecked; verify status:** Separate software-rendering results from hardware performance.
- [ ] **FUT-CMP-033** **Legacy unchecked; verify status:** Implement GPU worker capability and backend selection.
- [ ] **FUT-CMP-034** **Legacy unchecked; verify status:** Implement local Windows GPU worker with thermal limits.
- [ ] **FUT-CMP-035** **Legacy unchecked; verify status:** Investigate authorized Xbox compute worker restrictions.
- [ ] **FUT-CMP-036** **Legacy unchecked; verify status:** Investigate authorized PlayStation compute worker restrictions.
- [ ] **FUT-CMP-037** **Legacy unchecked; verify status:** Design network latency and transfer cost accounting.
- [ ] **FUT-CMP-038** **Legacy unchecked; verify status:** Implement distributed job aggregation and deterministic seeds.
- [ ] **FUT-CMP-039** **Legacy unchecked; verify status:** Test interrupted workers and corrupt artifacts.
- [ ] **FUT-CMP-040** **Legacy unchecked; verify status:** Document local-only deployment and rollback.
- [ ] **FUT-CMP-041** **Legacy unchecked; verify status:** Measure CPU server baseline before throughput claims.
- [ ] **FUT-CMP-042** **Legacy unchecked; verify status:** Qualify end-to-end remote build and artifact retrieval.

#### Black Live cross-device development (18 tasks)

- [ ] **FUT-LIVE-001** **Legacy unchecked; verify status:** Define project sync protocol and version negotiation.
- [ ] **FUT-LIVE-002** **Legacy unchecked; verify status:** Authenticate and pair devices with explicit approval.
- [ ] **FUT-LIVE-003** **Legacy unchecked; verify status:** Encrypt transport and scope project access.
- [ ] **FUT-LIVE-004** **Legacy unchecked; verify status:** Content-addressed asset transfer and delta sync.
- [ ] **FUT-LIVE-005** **Legacy unchecked; verify status:** Versioned scene command replication.
- [ ] **FUT-LIVE-006** **Legacy unchecked; verify status:** Conflict detection and merge policy.
- [ ] **FUT-LIVE-007** **Legacy unchecked; verify status:** Offline edits and reconnection.
- [ ] **FUT-LIVE-008** **Legacy unchecked; verify status:** Remote play preview and input routing.
- [ ] **FUT-LIVE-009** **Legacy unchecked; verify status:** Remote logs and crash diagnostics.
- [ ] **FUT-LIVE-010** **Legacy unchecked; verify status:** Live material and scene updates.
- [ ] **FUT-LIVE-011** **Legacy unchecked; verify status:** Safe hot reload and rollback.
- [ ] **FUT-LIVE-012** **Legacy unchecked; verify status:** Collaborative presence and ownership.
- [ ] **FUT-LIVE-013** **Legacy unchecked; verify status:** Multiplayer editing permissions and audit log.
- [ ] **FUT-LIVE-014** **Legacy unchecked; verify status:** Bandwidth limits and resumable transfer.
- [ ] **FUT-LIVE-015** **Legacy unchecked; verify status:** Desktop-to-mobile preview qualification.
- [ ] **FUT-LIVE-016** **Legacy unchecked; verify status:** Desktop-to-console preview qualification when authorized.
- [ ] **FUT-LIVE-017** **Legacy unchecked; verify status:** Desktop-to-VR editing continuity.
- [ ] **FUT-LIVE-018** **Legacy unchecked; verify status:** Cross-device project compatibility and recovery tests.

#### Black Device Simulator and zero-purchase qualification (20 tasks)

- [ ] **FUT-SIM-001** **Legacy unchecked; verify status:** Define declarative device capability profiles.
- [ ] **FUT-SIM-002** **Legacy unchecked; verify status:** Simulate controller buttons axes deadzones and disconnects via keyboard.
- [ ] **FUT-SIM-003** **Legacy unchecked; verify status:** Simulate touch multitouch gestures and rotation.
- [ ] **FUT-SIM-004** **Legacy unchecked; verify status:** Simulate VR head and controller poses.
- [ ] **FUT-SIM-005** **Legacy unchecked; verify status:** Simulate stereo views and tracking loss.
- [ ] **FUT-SIM-006** **Legacy unchecked; verify status:** Simulate TV safe area and focus navigation.
- [ ] **FUT-SIM-007** **Legacy unchecked; verify status:** Simulate screen sizes DPI and aspect ratios.
- [ ] **FUT-SIM-008** **Legacy unchecked; verify status:** Enforce configurable memory and storage budgets.
- [ ] **FUT-SIM-009** **Legacy unchecked; verify status:** Model feature availability and fallback selection.
- [ ] **FUT-SIM-010** **Legacy unchecked; verify status:** Simulate suspend resume and lifecycle events.
- [ ] **FUT-SIM-011** **Legacy unchecked; verify status:** Inject network latency loss and disconnection.
- [ ] **FUT-SIM-012** **Legacy unchecked; verify status:** Test low-resource and headless modes.
- [ ] **FUT-SIM-013** **Legacy unchecked; verify status:** Automate input replay and golden scene tests.
- [ ] **FUT-SIM-014** **Legacy unchecked; verify status:** Label synthetic performance separately from hardware.
- [ ] **FUT-SIM-015** **Legacy unchecked; verify status:** Maintain free SDK and CI availability matrix.
- [ ] **FUT-SIM-016** **Legacy unchecked; verify status:** Document no mandatory hardware purchases and no Apple costs.
- [ ] **FUT-SIM-017** **Legacy unchecked; verify status:** Recruit opt-in community testers with reproducible builds.
- [ ] **FUT-SIM-018** **Legacy unchecked; verify status:** Record device model driver runtime and test evidence.
- [ ] **FUT-SIM-019** **Legacy unchecked; verify status:** Require real hardware for official compatibility claims.
- [ ] **FUT-SIM-020** **Legacy unchecked; verify status:** Require restricted SDK approval and prohibit unauthorized workarounds.

### Linux platform

Source: [BLACK_ENGINE_LINUX_ROADMAP.md](BLACK_ENGINE_LINUX_ROADMAP.md).

#### Phase 0 — Baseline and CI (P0)

- [x] **LNX-001** **Source records scoped completion:** Reproduce and diagnose failed Ubuntu 24.04 Linux CPU/Vulkan-discovery GitHub Actions run; retain actionable logs.
- [x] **LNX-002** **Source records scoped completion:** Repair portable CPU-only Linux CI; pass all five research test targets on Ubuntu with system Vulkan headers.
- [x] **LNX-003** **Source records scoped completion:** Add Clang build and warnings-as-errors configuration for Linux CPU portable subset; fix portability warnings.
- [ ] **LNX-004** **Legacy unchecked; verify status:** Define Linux distro/compiler/driver/WSI support matrix, hardware inventory and test ownership.
- [ ] **LNX-005** **Legacy unchecked; verify status:** Add reproducible CI container/dependency setup and cache discipline; pin action versions and record packages.
- [ ] **LNX-006** **Legacy unchecked; verify status:** Establish Windows CI nonregression and baseline smoke checks before platform refactors.
- [ ] **LNX-007** **Legacy unchecked; verify status:** Add platform capability report and release status table (built / starts / draws / tested / shipped) to documentation.
- [ ] **LNX-008** **Legacy unchecked; verify status:** Audit Win32-only APIs, exported headers, build assumptions, runtime resource paths and bundled shader dependencies.

#### Phase 1 — Core OS and build system (P0/P1)

- [ ] **LNX-009** **Legacy unchecked; verify status:** Specify first-party platform contracts for app lifecycle, native window handles, events, input, display and clocks.
- [ ] **LNX-010** **Legacy unchecked; verify status:** Split platform-neutral application loop from Win32 `wWinMain` launcher; create Linux `main`.
- [ ] **LNX-011** **Legacy unchecked; verify status:** Port monotonic clock, pacing, sleeping, thread/process helpers and environment variables to Linux/POSIX.
- [ ] **LNX-012** **Legacy unchecked; verify status:** Port file IO, UTF-8 paths, directory creation, mappings and streamable BSX asset reads without Windows handles.
- [ ] **LNX-013** **Legacy unchecked; verify status:** Split diagnostics into portable GPU/engine metrics and OS-specific /proc or equivalent implementations.
- [ ] **LNX-014** **Legacy unchecked; verify status:** Remove Win32 types from common RHI and renderer public headers; use typed opaque platform descriptors.
- [ ] **LNX-015** **Legacy unchecked; verify status:** Isolate Win32/Direct3D/OpenGL build inputs behind platform gates; Linux builds only supported native backends.
- [ ] **LNX-016** **Legacy unchecked; verify status:** Introduce `BLACK_ENGINE_PLATFORM_LINUX` and graphics build options, explicit mutual exclusions and sane defaults.
- [ ] **LNX-017** **Legacy unchecked; verify status:** Replace hard-coded Windows paths/SDK assumptions with portable CMake system discovery; enable C++23 GCC/Clang.
- [ ] **LNX-018** **Legacy unchecked; verify status:** Define reproducible resource lookup for local development, installed bundles and portable archives.
- [ ] **LNX-019** **Legacy unchecked; verify status:** Add lifecycle/input/window abstraction unit tests independent of Vulkan.
- [ ] **LNX-020** **Legacy unchecked; verify status:** Validate portable CPU library/asset loaders under ASan/UBSan and Linux file/permission edge cases.

#### Phase 2 — Vulkan initialization and WSI (P0/P1)

- [ ] **LNX-021** **Legacy unchecked; verify status:** Implement Linux Vulkan loader via `dlopen`/`dlsym` or reviewed system loader abstraction; avoid `vulkan-1.dll`.
- [ ] **LNX-022** **Legacy unchecked; verify status:** Refactor instance/device creation for platform-neutral and optional WSI instance extensions.
- [ ] **LNX-023** **Legacy unchecked; verify status:** Implement X11/XCB or Xlib native window lifecycle and Vulkan surface creation.
- [ ] **LNX-024** **Legacy unchecked; verify status:** Implement native Wayland display connection, `xdg-shell` toplevel configure/ack/close lifecycle.
- [ ] **LNX-025** **Legacy unchecked; verify status:** Implement `VK_KHR_wayland_surface` integration, mandatory extension checks and compositor error diagnostics.
- [ ] **LNX-026** **Legacy unchecked; verify status:** Choose WSI at runtime: explicit Wayland/X11 override, sensible session detection and transparent fallback policy.
- [ ] **LNX-027** **Legacy unchecked; verify status:** Select presentation-capable queue family and surface capabilities for each WSI path.
- [ ] **LNX-028** **Legacy unchecked; verify status:** Negotiate swapchain color formats/color spaces (notably BGRA vs RGBA) and align pipeline/present/blit behavior.
- [ ] **LNX-029** **Legacy unchecked; verify status:** Implement robust image acquisition, fencing, resize, minimized/zero-size handling and out-of-date/suboptimal recreation.
- [ ] **LNX-030** **Legacy unchecked; verify status:** Implement present modes, frame pacing, HiDPI scale, logical vs pixel resolution and monitor changes.
- [ ] **LNX-031** **Legacy unchecked; verify status:** Handle Vulkan layer/driver selection, missing ICDs, optional extensions and device-loss recovery gracefully.
- [ ] **LNX-032** **Legacy unchecked; verify status:** Port Vulkan pipeline cache and file persistence with portable paths and strict cache invalidation.
- [ ] **LNX-033** **Legacy unchecked; verify status:** Validate shader/SPIR-V discovery, compiler artifact sync and launch-from-arbitrary-directory behavior.
- [ ] **LNX-034** **Legacy unchecked; verify status:** Add deterministic Vulkan triangle and clear-color render/swapchain readback on X11 and Wayland.

#### Phase 3 — Desktop usability (P1)

- [ ] **LNX-035** **Legacy unchecked; verify status:** Map keyboard keys, modifiers, key repeat and text input with correct locale/layout behavior.
- [ ] **LNX-036** **Legacy unchecked; verify status:** Add relative-pointer/mouse motion, pointer lock and raw-like camera input using valid compositor protocols.
- [ ] **LNX-037** **Legacy unchecked; verify status:** Implement cursor visibility, focus/capture behavior and input release on window deactivation.
- [ ] **LNX-038** **Legacy unchecked; verify status:** Add gamepad enumeration/input, hotplug and mappings with explicit Linux API choice.
- [ ] **LNX-039** **Legacy unchecked; verify status:** Add clipboard, file dialogs, drag-and-drop and optional desktop portal integration behind feature contracts.
- [ ] **LNX-040** **Legacy unchecked; verify status:** Add fullscreen, maximize, minimize, window decorations and DPI-aware layout across WMs/compositors.
- [ ] **LNX-041** **Legacy unchecked; verify status:** Document Wayland policy: no arbitrary global window repositioning; transparent windows only as allowed by compositor; no bypass of desktop security.
- [ ] **LNX-042** **Legacy unchecked; verify status:** Test GNOME, KDE, wlroots family and X11 WMs; list compositor-specific unsupported features honestly.
- [ ] **LNX-043** **Legacy unchecked; verify status:** Add graceful event-loop integration, signal handling, crash reports, logs and clean shutdown tests.

#### Phase 4 — Full engine and asset parity (P1/P2)

- [ ] **LNX-044** **Legacy unchecked; verify status:** Port sample scene, renderer/frame graph and all enabled Vulkan passes to native Linux.
- [ ] **LNX-045** **Legacy unchecked; verify status:** Validate Black Mesh cluster generation, indirect draw, HZB, streaming and residency against Windows same-content fixtures.
- [ ] **LNX-046** **Legacy unchecked; verify status:** Validate Black Horizon atmosphere, sun shadows, clipmaps, direct light, fog/cloud experimental paths and color output.
- [ ] **LNX-047** **Legacy unchecked; verify status:** Implement portable GPU feature/capability gates and honest fallback for unsupported Vulkan features.
- [ ] **LNX-048** **Legacy unchecked; verify status:** Test import pipeline for OBJ/GLB/BSX assets and path case sensitivity; reject missing assets with useful errors.
- [ ] **LNX-049** **Legacy unchecked; verify status:** Port screenshot/readback, debugging controls and deterministic image-capture fixture runner.
- [ ] **LNX-050** **Legacy unchecked; verify status:** Verify shader precision, viewport origin, render-target swizzle, gamma/HDR and CPU/GPU data ABI across drivers.
- [ ] **LNX-051** **Legacy unchecked; verify status:** Establish cross-OS and cross-vendor visual tolerance metrics; preserve raw fixtures and explain deviations.
- [ ] **LNX-052** **Legacy unchecked; verify status:** Add automated bounded reference scenes: empty, triangle, textured mesh, moving camera, resize, streaming and device loss.

#### Phase 5 — Quality, distribution, release (P1/P2)

- [ ] **LNX-053** **Legacy unchecked; verify status:** Add headless/virtual-display CI smoke where possible; distinguish software ICD/Mesa from hardware results.
- [ ] **LNX-054** **Legacy unchecked; verify status:** Establish physical hardware matrix: NVIDIA proprietary/Mesa, AMD RADV and Intel ANV (where devices are available).
- [ ] **LNX-055** **Legacy unchecked; verify status:** Test supported Ubuntu LTS, Fedora, Arch and Linux Mint environments with minimum package requirements.
- [ ] **LNX-056** **Legacy unchecked; verify status:** Run Vulkan validation layers, ASan/UBSan, crash recovery and long-run bounded soak tests with thermal limits.
- [ ] **LNX-057** **Legacy unchecked; verify status:** Measure frame-time percentiles, CPU/GPU memory and loading time against equivalent Windows Vulkan workload and hardware; no idle-FPS claims.
- [ ] **LNX-058** **Legacy unchecked; verify status:** Implement portable standalone archive and installed layout with licenses, shaders, checksums and version provenance.
- [ ] **LNX-059** **Legacy unchecked; verify status:** Evaluate AppImage, Flatpak and distro-native packages after direct archive works; document sandbox/portal tradeoffs.
- [ ] **LNX-060** **Legacy unchecked; verify status:** Publish automated release CI for Linux x86_64 with reproducible build metadata and unsigned-artifact notices.
- [ ] **LNX-061** **Legacy unchecked; verify status:** Prepare Linux getting-started, common Vulkan/driver/Wayland/X11 troubleshooting and developer porting guides.
- [ ] **LNX-062** **Legacy unchecked; verify status:** Recruit external Linux testers, validate issue reproductions and maintain a severity-ranked compatibility list.
- [ ] **LNX-063** **Legacy unchecked; verify status:** Require separate Windows regression, Linux build, Linux runtime, hardware validation and feature qualification gates for release signoff.
- [ ] **LNX-064** **Legacy unchecked; verify status:** Ship optional Linux preview only after verified clean-room installation, graphics hardware smoke, documented limitations and explicit release approval.

### Black Horizon lighting definition of done

Source: [BLACK_HORIZON_V1_ROADMAP.md](BLACK_HORIZON_V1_ROADMAP.md).

#### 16. Black-Horizon v1 definition of done

- [ ] **FORGE-HZN-001** **Qualification gate:** User can add/disable/rotate sun and local lights in a saved scene.
- [ ] **FORGE-HZN-002** **Qualification gate:** Sky changes smoothly through dawn/day/dusk/night; sun disk aligned with lighting.
- [ ] **FORGE-HZN-003** **Qualification gate:** Skylight illuminates shaded surfaces with actual environment information.
- [ ] **FORGE-HZN-004** **Qualification gate:** Metal and rough materials reflect correctly filtered sky/HDRI; no fake studio cards required.
- [ ] **FORGE-HZN-005** **Qualification gate:** Multiple lights work with documented falloff; spot/point shadows operate.
- [ ] **FORGE-HZN-006** **Qualification gate:** Sun cascaded shadows remain stable as camera moves; correct across nonuniform transforms.
- [ ] **FORGE-HZN-007** **Qualification gate:** PBR textures and tangent-space normals work on authored models.
- [ ] **FORGE-HZN-008** **Qualification gate:** HDR/exposure/tone map yields stable nonclipped display output.
- [ ] **FORGE-HZN-009** **Qualification gate:** AO and aerial perspective are integrated correctly and can be disabled.
- [ ] **FORGE-HZN-010** **Qualification gate:** Bounded probe/lightmap GI gives convincing indirect response; static/dynamic caveats documented.
- [ ] **FORGE-HZN-011** **Qualification gate:** Same reference asset renders correctly through classic and Black-Mesh v1 pathways, including LOD and streaming transitions.
- [ ] **FORGE-HZN-012** **Qualification gate:** Scene light/material/sky settings save/load and are controllable without editing code.
- [ ] **FORGE-HZN-013** **Qualification gate:** D3D12/Vulkan Debug and Release tests plus visual golden-image suites pass.
- [ ] **FORGE-HZN-014** **Qualification gate:** On the reference RTX 4060 Laptop, performance is measured and documented, with a 1080p/60 target quality setting where feasible.
- [ ] **FORGE-HZN-015** **Qualification gate:** Unsupported graphics backends provide explicit feature flags and a stable fallback without crashing.
- [ ] **FORGE-HZN-016** **Qualification gate:** No regression to Black-Mesh tests, residency, culling, or visual correctness.

### Importer qualification checklist

Source: [BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md).

#### 5. Acceptance checklist to copy for each new format or capability

- [ ] **FORGE-IQ-001** **Qualification gate:** Scope contract and exact format/version / backend route documented.
- [ ] **FORGE-IQ-002** **Qualification gate:** License and source revision verified; independent test copies are byte-exact.
- [ ] **FORGE-IQ-003** **Qualification gate:** Source size, decoded dimensions, aggregate counts and arithmetic caps declared.
- [ ] **FORGE-IQ-004** **Qualification gate:** Valid analytic fixtures and independent reference/exporter pass.
- [ ] **FORGE-IQ-005** **Qualification gate:** Unknown required features and malformed dependencies fail with clear diagnostics.
- [ ] **FORGE-IQ-006** **Qualification gate:** Multiple materials/parts/object IDs and transform/topology semantics preserved where supported.
- [ ] **FORGE-IQ-007** **Qualification gate:** Correct color/normal/tangent/UV, texture dependency and image decode route.
- [ ] **FORGE-IQ-008** **Qualification gate:** Animated rigs/morphs/curve samples match independent reference where supported.
- [ ] **FORGE-IQ-009** **Qualification gate:** CPU source and cooked runtime deformation agree within measured tolerance; exact lanes tested at subframe boundaries.
- [ ] **FORGE-IQ-010** **Qualification gate:** Native renderer CPU and GPU results independently verified on each claimed backend/profile.
- [ ] **FORGE-IQ-011** **Qualification gate:** GPU resources are stable over multiple frames/actors; invalid input, resize, rebind and retirement recover.
- [ ] **FORGE-IQ-012** **Qualification gate:** Existing engine fixtures and prior format behavior regressions preserved.
- [ ] **FORGE-IQ-013** **Qualification gate:** Versioned deterministic cook/load; older versions still read or fail explicitly.
- [ ] **FORGE-IQ-014** **Qualification gate:** Editor retains stable identity and unrelated data; meaningful actual visible edit/undo/save/reopen demonstrated if claimed.
- [ ] **FORGE-IQ-015** **Qualification gate:** New package builds, audits, verifies manifest, extracts and runs without source or authoring-tool dependency.
- [ ] **FORGE-IQ-016** **Qualification gate:** Windows local and hosted, Linux GCC and Clang local or hosted gate passed; physical GPU evidence per claimed platform.
- [ ] **FORGE-IQ-017** **Qualification gate:** Published run/commit/test identifiers, quantitative evidence and known limitations; all required gates pass before changing milestone checkbox.

## Additional specialized engineering and qualification work

### Asset pipeline foundations (existing BAP-C identifiers)

Source: [BLACK_ASSET_PIPELINE_ROADMAP.md](BLACK_ASSET_PIPELINE_ROADMAP.md).

- [ ] **BAP-C01** **Review / reconcile:** Versioned format registry and adapters - Header/signature and capability probing; explicit format, supported subset and route (direct, optional bridge, unavailable).
- [ ] **BAP-C02** **Review / reconcile:** Shared semantic asset representation - Stable asset/object IDs, unit scale, axes, hierarchy, transforms, streams, materials, texture dependencies, skeletons and animation; explicit dropped-data diagnostics.
- [ ] **BAP-C03** **Review / reconcile:** Bounded import worker - Project-contained dependency paths, size/depth limits, checked arithmetic, cancellation and timeout, malformed-file tests; no execution of embedded scripts; preserve last good result on error.
- [ ] **BAP-C04** **Review / reconcile:** Mesh and animation normalization - Winding, normals, tangents, UVs, indices, rigging, morphs, animation timebase and interpolation; known-scale and axis fixtures.
- [ ] **BAP-C05** **Review / reconcile:** Texture/material pipeline - Correct linear/sRGB, HDR, alpha, normal conventions, packed channels, mipmaps, arrays/cubes, UDIM, CPU decode/transcode fallback where supported.
- [ ] **BAP-C06** **Review / reconcile:** Import/cook/reimport transaction - Source hashes and options, stable IDs, atomic staging, undo/redo, save/reopen, deterministic fixture output and fresh packaged launch without authoring tools.
- [ ] **BAP-C07** **Review / reconcile:** Cross-platform qualification - MSVC Windows and GCC/Clang Linux CPU fixtures; Vulkan native GPU upload/render checks separately on each OS, Windows-specific backends independently; software Vulkan is not physical hardware qualification.
- [ ] **BAP-C08** **Review / reconcile:** AI/editor/BlackBridge API - Same validated operations for humans and AI; structured preview, diagnostic, diff, cancel and commit.
- [ ] **BAP-C09** **Review / reconcile:** Licensed optional conversions - Pin libraries and versions, review licenses and SDK OS availability; no proprietary app/SDK purchase commitment. Do not claim native support for conversion-only paths.
- [ ] **BAP-C10** **Review / reconcile:** Performance and regression record - Cold/warm import time, peak memory, source/cooked bytes, malformed inputs, fixture revisions and supported features per platform.

### Scene interchange production gates (existing scoped gate identifiers)

Source: [BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

- [ ] **INTERCHANGE-U-01** **Qualification gate:** All four containers - Equivalent ASCII/crate/auto extension/valid multi-member USDZ, matching normalized scene payload at same declared time, invalid signature/ZIP layout refused.
- [ ] **INTERCHANGE-U-02** **Qualification gate:** Composition/resolution - Root activation/overrides, sublayer precedence/offset, internal/external references, variants/payloads, bounded graphs/cycles, repeated dependency identity, closed root-contained snapshots and no network/escaping paths. Unsupported authored arcs clearly denied.
- [ ] **INTERCHANGE-U-03** **Qualification gate:** Geometry and hierarchy - Transforms, reflected/nonuniform normals/tangents, UV interpolation, material subset partitioning, triangulation, instances/visibility, original stable identity; changing topology distinct from skinned deformers.
- [ ] **INTERCHANGE-U-04** **Qualification gate:** Materials and assets - PreviewSurface factors/textures and color-space/channel semantics, UV transforms and texture dependency safety; independent material reference comparison. Explicit policy for shader networks that cannot be translated.
- [ ] **INTERCHANGE-U-05** **Qualification gate:** Animated scene - Independently measured sample clocks, composition offsets, transforms, deforming geometry, topology changes, USD skel or explicit documented alternative route; runtime seek/replay.
- [ ] **INTERCHANGE-U-06** **Qualification gate:** Authoring and operations - Native source adapter versus installed SDK route clearly named; source unchanged, repeat/reimport, editable scene metadata where claimed, cancellable worker and isolated dependency handling.
- [ ] **INTERCHANGE-B-01** **Qualification gate:** File/version compatibility - Declared supported versions/header/compression/platform combinations; actual Windows and Linux source files imported with pinned host; version mismatch diagnostics; no automatic installation or script execution.
- [ ] **INTERCHANGE-B-02** **Qualification gate:** Mesh/scene identity - Multiple objects and mesh primitives, mirrored transforms, parent hierarchy, material split, evaluated geometry and supported modifier policy, units; all required scene geometry accounted for end-to-end.
- [ ] **INTERCHANGE-B-03** **Qualification gate:** Material fidelity - Packed and permitted project-scoped image resources, PBR base/metal/rough/normal/emission/alpha as supported, data vs color sampling, UV seams; reject node graphs that cannot translate.
- [ ] **INTERCHANGE-B-04** **Qualification gate:** Real animation - Multiple rigs, clips, rigid animation mixed with skinned deformation, poses at known reference times, morph/shape key policy and exact authored semantics vs bake; no silent lost objects or clips.
- [ ] **INTERCHANGE-B-05** **Qualification gate:** Dependencies and trust - Linked resources and external path policy, parser/version/automatic execution protections, explicit trusted source workflow; malicious and untrusted access requires genuine isolation rather than reliance on script disabling.
- [ ] **INTERCHANGE-B-06** **Qualification gate:** Runtime/authoring - Native source route versus external Blender conversion explicitly named, original blend remains editable; validated cooked .bchar and CPU/GPU scene playback without Blender. Reimport/new output and failure recovery.
- [ ] **INTERCHANGE-A-01** **Qualification gate:** SDK/storage variants - Exact pinned SDK and license, offline C++ build Windows/Linux; Ogawa, HDF5 only if independently supported; reject incorrect headers and unsupported variants.
- [ ] **INTERCHANGE-A-02** **Qualification gate:** Polygon topology - Triangles/quads/concave planar polygons, normals/UV scopes, mirrored units/up/winding, changing topology/part counts, stable named face partitions, invalid boundaries rejected.
- [ ] **INTERCHANGE-A-03** **Qualification gate:** Time and geometry schemas - Property-clock floor/exact sampling, negative/nonzero seconds, transforms, visibility, subdivision/curves/points/camera/material/velocity explicit support or route/diagnostic; independent authoring application numerical oracle.
- [ ] **INTERCHANGE-A-04** **Qualification gate:** Runtime cache semantics - Default exact/hold, separately enabled continuous stable-topology interpolation with formally justified correspondence, safe fallback/discontinuity, repeated seeks and large out-of-core/streaming test.
- [ ] **INTERCHANGE-A-05** **Qualification gate:** Reliability - Bounded aggregate archive/work/CPU allocation, malformed cases with no state publication/crash, cache reuse, source-free headless and native render on claimed platforms.
- [ ] **INTERCHANGE-G-01** **Qualification gate:** Real input and source provenance: analytic input independent of importer implementation, actual DCC/SDK-generated fixture, plus independently authored licensed public corpus; exact source hash, expected numeric geometry, material and time oracle.
- [ ] **INTERCHANGE-G-02** **Qualification gate:** Transactional failure: successful import, deliberately malformed source and malformed cooked container, subsequent good import/replay; source/output hashes unchanged; runner distinguishes expected refusal exit from crash, timeout and silent acceptance.
- [ ] **INTERCHANGE-G-03** **Qualification gate:** Security: allowlisted file names/roots, resource budgets (decoded as well as encoded), malformed inputs, cancellation, dependency traversal/symlinks and race handling; process isolation against untrusted native library parsing. Neither CRC nor disabled auto-run certifies security.
- [ ] **INTERCHANGE-G-04** **Qualification gate:** Source-free runtime: fresh extracted package contains only intended cooked assets and specified runtime dependencies. Runtime plays after deleting temporary source copies; no network or installed authoring SDK needed. Deterministic output/version compatibility.
- [ ] **INTERCHANGE-G-05** **Qualification gate:** Graphics and performance: meaningful color/shadow/motion and numerical comparison for native Vulkan and D3D12 as claimed; CPU path remains usable; target hardware/OS matrix, large-scene budget, p50/p99 CPU/GPU frame time, peak memory, cancellation/recovery and repeated lifecycle. Software rendering is a separate row.
- [ ] **INTERCHANGE-G-06** **Qualification gate:** Operations: explicit route/diagnostic at public CLI/editor entry points; source provenance, safe reimport/undo/reload where present; supported platform/SDK installation, clean package and reproducible usage.
- [ ] **INTERCHANGE-G-07** **Qualification gate:** Final qualification: green relevant hosted compiler/CPU tests and recorded local real host/graphics evidence at exact revision; reviewed license and documented known limitations. No whole-format green check before each necessary gate is actually demonstrated.

### Engine v1 release gates

Source: [BLACK_ENGINE_V1_RELEASE_GATES.md](BLACK_ENGINE_V1_RELEASE_GATES.md).

- [ ] **FORGE-V1-001** **Qualification gate:** Import three neutral assets and show one editable test scene. Put the existing sky controls in the first panel. - Verify axes, units, pivots, bounds and material channels from Blender to a real engine view. Pin the camera and weather time for visual comparison. Confirm undo/redo, invalid edit rejection, and untouched save on cancel.
- [ ] **FORGE-V1-002** **Qualification gate:** Save, reopen, cook and package that same scene. - Restart from the saved profile; prove two scenes share stable asset identities across a rename. Corrupt/missing inputs fail loudly, preserving the previous bundle. Run the package from an empty directory without the authoring checkout or Blender.
- [ ] **FORGE-V1-003** **Qualification gate:** Make stalls and render-state errors diagnosable. - Add a graph dump and aliasing-off reference; compare images through resize and frames in flight. Separate cold PSO misses, compile time, upload time and waits. Record p95/p99, adapter, peak memory, and an asset or pass ID where possible.
- [ ] **FORGE-V1-004** **Qualification gate:** Qualify advertised targets independently. - Match the primary Windows Vulkan route against a D3D12 startup/first-pixel/resize control. Keep the existing Linux track separate: production native Linux GPU graphics is unsupported in this development preview; physical hardware and renderer qualification must pass before any support claim. Web preview needs its own input, memory, browser and payload gates; no desktop parity claim.

### Black Horizon production milestones

Source: [BLACK_HORIZON_V1_ROADMAP.md](BLACK_HORIZON_V1_ROADMAP.md).

- [ ] **BH-010** **Review / reconcile:** 3. BH-010 — RHI + frame graph for a lighting renderer (first)
- [ ] **BH-020** **Review / reconcile:** 4. BH-020 — HDR + camera-correct shading
- [ ] **BH-030** **Review / reconcile:** 5. BH-030 — editable Sun + local light actors
- [ ] **BH-040** **Review / reconcile:** 6. BH-040 — procedural sky and physical atmosphere
- [ ] **BH-050** **Review / reconcile:** 7. BH-050 — skylight + image-based lighting (major visual milestone)
- [ ] **BH-060** **Review / reconcile:** 8. BH-060 — real shadows
- [ ] **BH-070** **Review / reconcile:** 9. BH-070 — production PBR materials and texture workflow
- [ ] **BH-080** **Review / reconcile:** 10. BH-080 — atmospheric depth and ambient occlusion
- [ ] **BH-090** **Review / reconcile:** 11. BH-090 — indirect illumination (v1 bounded GI)
- [ ] **BH-100** **Review / reconcile:** 12. BH-100 — Black-Mesh + renderer unification
- [ ] **BH-110** **Review / reconcile:** 13. BH-110 — authoring, time of day and editor/debug experience
- [ ] **BH-120** **Review / reconcile:** 14. BH-120 — optimization, verification, v1 release

### Optimization workstreams and research hypotheses

Source: [BLACK_ENGINE_OPTIMIZATION_ROADMAP.md](BLACK_ENGINE_OPTIMIZATION_ROADMAP.md).

- [ ] **OPT-00** **Review / reconcile:** Benchmark truth and baseline recovery (P0, immediate). 1. Finalize VQ022 results, isolate/disallow failed modes and document each flag's quality and performance. Compare current disabled-experiment baseline against prior canonical reference in a controlled build; growing shader register pressure is a risk. Preserve experimental source and references without destructive cleanup. 2. Add deterministic benchmark runner and machine-readable report: camera tracks below/inside/above clouds, grazing horizon, sunrise/noon/night, wind, low/high coverage and extinction, real opaque/translucent geometry; static and moving. 320x180 diagnostics, 1080p and native 3200x1859 actual measurement; start short, cap workload to avoid overheating. Capture HDR + LDR, transmittance, GPU per pass and whole frame, CPU, VRAM, shader creation, frame percentiles, thermal/power context. Readback off for timed runs, separate image tests. 3. Add watchdog/safety, warmup, sample statistics, cache invalidation telemetry, reproducible launch presets. Diagnose D3D12 first-frame shader compile and teardown failures. Acceptance: reproducible baseline both APIs with raw artifacts, no hidden settings.
- [ ] **OPT-01** **Review / reconcile:** Shader specialization and hot-loop cleanup (P0). Separate canonical reference, local-cloud, planetary and experimental variants at pipeline creation. Capability-gate native features, prewarm/cache pipelines, remove dead branches and unnecessary registers from hot paths. Measure compile latency and instruction/register metrics where available. Check actual GPU captures for occupancy, divergence, bandwidth and ALU bottlenecks. Consider hoisting invariant geometry/phase and exact common subexpressions without changing accumulation ordering. Acceptance: reference identical, no unrelated regression, repeatable sustained gain; if not, do not promote.
- [ ] **OPT-02** **Review / reconcile:** Conservative planetary work elimination (P0). Use exact cell/brick coverage and conservative density bounds over the original midpoint samples, including FP guards, boundaries, wind and arbitrary sun directions. Skip only proven-zero sample groups while preserving fog integration/order; bound residual contributions only in explicitly approved tolerance mode. Short-circuit zero source and ground occlusion; prove bounds and test adversarial grazing and dense scenes. Build CPU property tests for interval/bounds, independent HDR optical oracle, native motion and coverage tests. Preserve original sample grid. Acceptance: strict full-frame reference tests and GPU benefit, no false empty classifications.
- [ ] **OPT-03** **Review / reconcile:** Spatial sunlight transport reuse (P0/P1 research). Split expensive solar transport from view shading. Start exact repeated-coordinate memoization/gradient data and fixed-sun invariants; measure hit rate before allocating cache. Design sparse world-space/planet-local brick cache keyed by density version, sun direction, wind/advection, shell parameters and precision. For nonidentical positions, investigate conservative intervals or certified polynomial integration; return cached result only if proof establishes output acceptance, otherwise full reference march. Invalidate selectively, double-buffer fence-safe publication, bounded residency, no stale light under changing sun/weather. Ordinary interpolated lighting is approximate and not default. Test daylight/sunset/night, camera movement, density edits, time rewind, brick boundaries, cache eviction/resize and failure. Measure cold misses, update cost, memory, hit rate and full-frame critical path. Acceptance: validated quality and net gain at actual resolution. Research may fail; retain fallback.
- [ ] **OPT-04** **Review / reconcile:** Shared GPU infrastructure (P1). FrameGraph resource lifetimes, transient aliasing with proof, barrier batching, async compute/graphics overlap only on independent resources, timeline/fence correctness, descriptor and pipeline caches, persistent upload rings, GPU-driven indirect dispatch, wave-level cooperative work capability-gated with portable fallback. Profile queue overlap and contention; avoid CPU waits and long compile stalls. Acceptance: validation clean, no leaks, resize/device teardown stress, measurable whole-frame gains on both APIs.
- [ ] **OPT-05** **Review / reconcile:** Black-Mesh production geometry (P1). Re-audit existing v1 and separate rewrite. Optimize hierarchy construction, traversal, HZB/occlusion, GPU work queues, compaction, material grouping, indirect submissions, conservative LOD/transition error and page residency. Asset import, compression, streaming prefetch, async decompression/upload and bounded VRAM, no redundant CPU-GPU copies. Test unique-geometry scenes, instances, camera cuts, thin/alpha geometry and moving meshes; maintain attributes and seams. Acceptance: actual unique triangle counts, same error budget/materials, image parity and time/memory comparison; no Nanite-equivalence claims.
- [ ] **OPT-06** **Review / reconcile:** Black-Horizon direct lighting, shadows, materials (P1). Complete physically coherent PBR/material texture workflows, editable lights, skylight/IBL and irradiance/specular prefiltering. Add real shadows with stable cascades first and research virtual shadow pages, cached static/dirty dynamic pages, page invalidation and filtering. Unify geometry visibility with lighting/shadows; preserve direct lighting reference and avoid redundant shadow evaluation. Add cloud shadow integration, correct atmosphere depth/translucency policy, local volumes and fog overlap. Acceptance: analytic/reference scene correctness, dynamic casters, sun animation, no leaks/ghosts, measured pass budgets.
- [ ] **OPT-07** **Review / reconcile:** Dynamic indirect lighting and reflections (P2). Design original Lumen-inspired hybrid GI architecture: geometry/surface representation, radiance/probe cache, screen-space valid hits with world-space fallback, optional hardware RT and portable software path; temporal reuse with disocclusion, motion/material/light invalidation and confidence. Start bounded diffuse GI oracle scenes, add glossy reflections, multi-bounce, moving emissives, thin geometry and leakage tests. Keep physically correct reference; any approximate solver needs explicit visual quality gate, not 'lossless' claims. Acceptance: against offline/independent reference, temporal stability, memory and critical-path timing, feature parity clearly scoped.
- [ ] **OPT-08** **Review / reconcile:** Planetary world and advanced weather (P2). Large-world precision, origin rebasing, curved atmosphere mapping, ground-to-space transitions, layered weather, cloud shadowing and physically coherent lighting, weather fronts and advection. Sparse clipmaps/brick occupancy and incremental updates with measured error, streaming budgets and fallback. Avoid whole-planet dense simulation. Test planet limb, sunrise, day/night, low altitude, in-cloud, orbital views, origin shifts and seams. Acceptance: continuous camera journey without discontinuities, stutter or stale lighting.
- [ ] **OPT-09** **Review / reconcile:** Engine runtime, assets, editor and tooling (P2/P3). Task/job scheduler and deterministic ownership, scene/ECS hot data layouts where profiling justifies them, parallel loading and streaming, asset cooking/versioning, editor scene inspector, material/weather authoring, render debug views, profiler/Black-Lab captures, undo/redo, crash recovery, serialization and packaging. Physics/audio/VFX/animation/scripting only after explicit module contracts and benchmarks. Test large scenes, interactive edit latency, resource lifetime, memory growth and deterministic replay.
- [ ] **OPT-10** **Review / reconcile:** Release and fair competition (P3). Full Release/Debug enabled test sweep, targeted native stress, soak tests, multiple GPU tiers including iGPU, memory and thermal safety, clean startup/shutdown, documentation, reproducible demos and benchmarks. Compare with other engines under equivalent image quality, scene complexity, hardware, render scale, GI, shadows and frame caps; disclose differences. Production default only for features that pass quality, performance and stability gates. No publish/commit/visibility change without user authorization.
- [ ] **FORGE-OPT-R-001** **Review / reconcile:** Conservative work certificates; keep strict reference and measure before adoption.
- [ ] **FORGE-OPT-R-002** **Review / reconcile:** Exact lattice and gradient factorization and reuse; keep strict reference and measure before adoption.
- [ ] **FORGE-OPT-R-003** **Review / reconcile:** Adaptive invalidation dependency graph; keep strict reference and measure before adoption.
- [ ] **FORGE-OPT-R-004** **Review / reconcile:** Sparse transmittance bricks with confidence and strict fallback; keep strict reference and measure before adoption.
- [ ] **FORGE-OPT-R-005** **Review / reconcile:** Shared GPU visibility and lighting work queues; keep strict reference and measure before adoption.
- [ ] **FORGE-OPT-R-006** **Review / reconcile:** Motion-coherent scheduling; keep strict reference and measure before adoption.
- [ ] **FORGE-OPT-R-007** **Review / reconcile:** Exact stationary frame reuse; keep strict reference and measure before adoption.
- [ ] **FORGE-OPT-R-008** **Review / reconcile:** Temporal reconstruction, denoisers, half-resolution, dynamic scaling and approximate interpolation opt-in experiments; keep strict reference and measure before adoption.

### Black Echo design and audio milestones

Source: [BLACK_ECHO_AUDIO_ROADMAP.md](BLACK_ECHO_AUDIO_ROADMAP.md).

#### 1. Portable mixer and offline reference

- [ ] **FORGE-ECHO-001** **Review / reconcile:** Fixed-capacity voice storage; immutable PCM assets, explicit ownership and lifetime.
- [ ] **FORGE-ECHO-002** **Review / reconcile:** Float stereo block mixing, gain and pan, loop and stop, deterministic block boundaries and bounded work; support zero-input silence.
- [ ] **FORGE-ECHO-003** **Review / reconcile:** Separate game/editor control from the real-time renderer; no blocking allocations, locks, logging or device calls in the render callback.
- [ ] **FORGE-ECHO-004** **Review / reconcile:** Explicit sample rate, channel layout, parameter validation and output policy. Test synthetic numeric signals, not copyrighted recordings.
- [ ] **FORGE-ECHO-005** **Review / reconcile:** Real-time device abstraction is separate: WASAPI on Windows, a native Linux backend, and browser AudioWorklet. The CPU reference remains testable without headphones or sound hardware.
#### 2. Playback and sound design

- [ ] **FORGE-ECHO-006** **Partial:** Windows shared endpoint negotiation, buffering, single-use ownership, cancellation and simulated bounded recovery are verified; measured latency/underruns, pause and physical device recovery remain open. [Recovery evidence](BLACK_ECHO_ENDPOINT_RECOVERY_2026-12-30.md).
- [ ] **FORGE-ECHO-007** **Review / reconcile:** Streaming/decoding on workers; WAV, then optional Ogg/FLAC with license review. Resampling and pitch, smooth control ramps, per-bus gain, filters and limiter.
- [ ] **FORGE-ECHO-008** **Review / reconcile:** Stable scene sound-source IDs, asset references, playback settings and persistent project serialization. Scene transport and undo/redo never mutate live callback state directly.
#### 3. Three-dimensional audio

- [ ] **FORGE-ECHO-009** **Review / reconcile:** Listener transform and velocity, emitter transforms and velocity, distance and directional attenuation, Doppler with bounded parameters.
- [ ] **FORGE-ECHO-010** **Review / reconcile:** Equal-power stereo reference, then documented HRTF dataset/license and binaural convolution; speaker layouts and headphone tests.
- [ ] **FORGE-ECHO-011** **Review / reconcile:** Update control state at scene cadence, interpolate audio parameters at sample cadence. No discontinuous clicks when moving sources or listener.
#### 4. Geometry-aware sound propagation

- [ ] **FORGE-ECHO-012** **Review / reconcile:** Start with CPU occlusion ray queries over a separate lightweight proxy of scene geometry. Define absorption/transmission coefficients by frequency band; smoothly interpolate direct-path gain/filter.
- [ ] **FORGE-ECHO-013** **Review / reconcile:** Early reflection paths with bounded bounce count, arrival delays and energy. CPU reference tests against simple rooms and walls; optional GPU ray batch only when it preserves reference correctness.
- [ ] **FORGE-ECHO-014** **Review / reconcile:** Late reverberation with stable decay, energy bounds and explicit environmental transitions. Room/portal partition and cached acoustic results for scalable worlds.
- [ ] **FORGE-ECHO-015** **Review / reconcile:** Separate acoustic query cadence from frame rate and sample-rate mixing: worker prepares results, callback consumes a bounded immutable snapshot. GPU is an optional accelerator for propagation, not a dependency for basic playback.
#### 5. Native editor and qualification

- [ ] **FORGE-ECHO-016** **Review / reconcile:** Optional audio emitters, listener preview, waveform, buses, materials, room/portal and propagation debug views. Save and reopen project settings, undo/redo controls, and headless simulation.
- [ ] **FORGE-ECHO-017** **Review / reconcile:** CI: exact numeric mixer tests, randomized ordinary block partitions, sanitizer runs, deterministic spatial fixtures, impulse-response energy/delay comparison, per-platform device smoke only where available.
- [ ] **FORGE-ECHO-018** **Review / reconcile:** Measure real-time CPU budget, dropout count, latency, memory, voice count, and acoustic query throughput separately. No subjective sound-quality or GPU performance claim until measured.
- [ ] **FORGE-ECHO-019** **Planned:** Qualify bounded WAV/FLAC/Ogg/Opus decoder workers and asset streaming; see BAP-I001 through I004 and E031 through E036 for direction-specific asset targets.
- [ ] **FORGE-ECHO-020** **Planned:** Implement anti-aliased resampling, rate conversion and streaming seek; preserve deterministic CPU mixer and immutable PCM lifetime until playback owner completes.
- [ ] **FORGE-ECHO-021** **Planned:** Persist audio emitters/listener/bus routing and room materials with versioned project save/reopen, edit and undo/redo.
- [ ] **FORGE-ECHO-022** **Planned:** Qualify HRTF dataset/license, binaural convolution and headphones/speaker layouts.
- [ ] **FORGE-ECHO-023** **Planned:** Room/portal partition and cached acoustic queries; controlled multi-bounce propagation and optional reference-matched GPU acceleration.
- [ ] **FORGE-ECHO-024** **Planned:** Qualify native Linux device backend and browser AudioWorklet independently; maintain no-device CPU reference.
- [ ] **FORGE-ECHO-025** **Planned:** Measure real-time dropout, clock, latency, CPU and peak memory budgets on actual devices, including representative movable Horizon emitter.

- [x] **FORGE-ECHO-DONE-001** **Source records scoped completion:** Initial implementation: Black Echo V1; scoped evidence in source, not a claim of full audio production readiness.
- [x] **FORGE-ECHO-DONE-002** **Source records scoped completion:** Native output checkpoint: WASAPI V1; scoped evidence in source, not a claim of full audio production readiness.
- [x] **FORGE-ECHO-DONE-003** **Source records scoped completion:** Continuous output and game-side command queue; scoped evidence in source, not a claim of full audio production readiness.
- [x] **FORGE-ECHO-DONE-004** **Source records scoped completion:** Positional stereo reference: listener and mono emitters; scoped evidence in source, not a claim of full audio production readiness.
- [x] **FORGE-ECHO-DONE-005** **Source records scoped completion:** Playback rate, parameter transitions and Doppler (30 December 2026); scoped evidence in source, not a claim of full audio production readiness.
- [x] **FORGE-ECHO-DONE-006** **Source records scoped completion:** Geometry-proxy direct-path acoustics (30 December 2026); scoped evidence in source, not a claim of full audio production readiness.
- [x] **FORGE-ECHO-DONE-007** **Source records scoped completion:** First-order specular reflection and delay reference (30 December 2026); scoped evidence in source, not a claim of full audio production readiness.
- [x] **FORGE-ECHO-DONE-008** **Source records scoped completion:** Live voice reflection routing and tails (30 December 2026); scoped evidence in source, not a claim of full audio production readiness.
- [x] **FORGE-ECHO-DONE-009** **Source records scoped completion:** Late-room reverberation and Scene bridge (30 December 2026); scoped evidence in source, not a claim of full audio production readiness.

### Black-Mesh separate engineering backlog

Source: [BACKEND_OPEN_TASKS.md](BACKEND_OPEN_TASKS.md).

- [ ] **FORGE-BM-001** **Review / reconcile:** P0-B — GPU LOD traversal and renderer hardening — FIRST HARDENING CHECKPOINT COMPLETE: CPU validator rejects malformed roots, duplicate roots, invalid coarse-cluster references, invalid base children and self-referential node links.
- [ ] **FORGE-BM-002** **Review / reconcile:** P0-B — GPU LOD traversal and renderer hardening — FIRST HARDENING CHECKPOINT COMPLETE: Full-descent node/base-cluster counts prove the valid hierarchy fits exact next-frontier/selection capacities.
- [ ] **FORGE-BM-003** **Review / reconcile:** P0-B — GPU LOD traversal and renderer hardening — FIRST HARDENING CHECKPOINT COMPLETE: Renderer covers empty scenes, deep single-root trees, all-fine, all-coarse and independently located genuine mixed-depth frontiers.
- [ ] **FORGE-BM-004** **Review / reconcile:** P0-B — GPU LOD traversal and renderer hardening — FIRST HARDENING CHECKPOINT COMPLETE: Repeated camera frames preserve exact selection without atlas rebuild/transform refresh.
- [ ] **FORGE-BM-005** **Review / reconcile:** P0-B — GPU LOD traversal and renderer hardening — FIRST HARDENING CHECKPOINT COMPLETE: Two simultaneous LOD entities validate independently; live removal of one/all entities and post-retirement re-add/rebuild pass.
- [ ] **FORGE-BM-006** **Review / reconcile:** P0-B — GPU LOD traversal and renderer hardening — FIRST HARDENING CHECKPOINT COMPLETE: The pass exposed and fixed a real bug: IndirectDraw GPU timestamp scope was opened per atlas, causing the second atlas in a frame to fail on both backends. Timing is now frame-wide around the full atlas draw loop.
- [ ] **FORGE-BM-007** **Review / reconcile:** P0-B — GPU LOD traversal and renderer hardening — FIRST HARDENING CHECKPOINT COMPLETE: The exact-set CPU mirror remains enabled in these tests and catches duplicate/omitted cluster selections and source-coverage loss.
- [ ] **FORGE-BM-008** **Review / reconcile:** P0-B — GPU LOD traversal and renderer hardening — FIRST HARDENING CHECKPOINT COMPLETE: Leaf emission now receives explicit compacted-payload, cluster-record and draw capacities; malformed counts/IDs fail closed and bounded atomic reservation prevents draw-count/indirect-output overflow. D3D12 adversarial hardware tests and D3D12/Vulkan focused/full regression pass. disabled.
- [ ] **FORGE-BM-009** **Review / reconcile:** P0-B — GPU LOD traversal and renderer hardening — FIRST HARDENING CHECKPOINT COMPLETE: true OS/driver device destruction and full device/resource recreation (deterministic post-submit injected failure is already verified);
- [ ] **FORGE-BM-010** **Review / reconcile:** P0-B — GPU LOD traversal and renderer hardening — FIRST HARDENING CHECKPOINT COMPLETE: production-scale multi-view/projected-error and memory/residency stress (the policy itself is already implemented and hardware-verified).
- [ ] **FORGE-BM-011** **Partial scope:** P0-C — reduce steady-state memory and work: [partially complete] Share immutable atlas data safely across entities using a stable asset identity: GPU geometry/child refs and immutable CPU node/cluster records, child refs, triangle counts and CSR ancestry now share by exact `MeshData` ownership.
- [ ] **FORGE-BM-012** **Review / reconcile:** P0-C — reduce steady-state memory and work: [complete for current atlas design] Keep per-instance transforms and compact world bounds separate from immutable local geometry/topology.
- [ ] **FORGE-BM-013** **Review / reconcile:** P0-C — reduce steady-state memory and work: [complete for current atlas design] Exact mutable GPU/readback/CPU atlas residency is instrumented and lifetime-tested. Normal runtime allocates no atlas readback buffer and performs no CPU-oracle/fence-wait validation unless `BLACK_ENGINE_VALIDATE_GPU_LOD=1`; dedicated D3D12/Vulkan tests cover both modes.
- [ ] **FORGE-BM-014** **Partial scope:** P0-C — reduce steady-state memory and work: [partially complete] Current Release D3D12 1,024-triangle stress measurements: 112,504 B shared GPU, 41,296 B shared CPU, 35,256 B mutable GPU, 1,608 B readback and 24,704 B mutable CPU. Extend to larger imported assets, staging/transient memory, real descriptor allocator usage and actual residency budgets.
- [ ] **FORGE-BM-015** **Review / reconcile:** P0-C — reduce steady-state memory and work: Add explicit cache invalidation, fence-safe retirement, device-loss recovery and bounded eviction behavior.
- [ ] **FORGE-BM-016** **Partial scope:** P1 — production-safe mixed-LOD transitions and attributes: [partially complete] Curved/non-planar seams now support a bounded fine-boundary polyline morph (default path stretch ≤1.25× coarse chord) while retaining exact shared edges after retriangulation; long detours and attribute conflicts fail transactionally.
- [ ] **FORGE-BM-017** **Partial scope:** P1 — production-safe mixed-LOD transitions and attributes: [partially complete] A three-neighbor coarse triangle is verified across all three mixed-LOD edges and in reversed seam order; one connected coarse surface with two independent inner hole loops is verified; and an asymmetric 2/1/2/1 fine subdivision around one hole proves differing boundary distributions. Non-rectangular/complex open boundaries, larger representative neighbor sets, branching/non-manifold ambiguity and real-asset coverage remain open.
- [ ] **FORGE-BM-018** **Partial scope:** P1 — production-safe mixed-LOD transitions and attributes: [partially complete] Normals, tangents, UV0 and per-triangle material IDs now have validated propagation through clustering, QEM and compatible seam stitching. Production material resolve plus skin weights/deformation semantics remain.
- [ ] **FORGE-BM-019** **Review / reconcile:** P1 — production-safe mixed-LOD transitions and attributes: Choose and document topology stitching, morphing, skirts or a hybrid; validate temporal stability and prevent cracks/popping.
- [ ] **FORGE-BM-020** **Partial scope:** P1 — production-safe mixed-LOD transitions and attributes: [partially complete] Adversarial seam fixtures now cover a ~20,000:1 sliver triangle outside the declared tolerance, large-origin quantized coordinates, near-coincident edges, reversed winding, non-manifold input, attribute discontinuities and exact zero-area rejection. Continue with representative real assets and more complex boundary distributions.
- [ ] **FORGE-BM-021** **Review / reconcile:** P2 — robust base-ingestion clustering and simplification: Keep Morton clustering as a verified fallback.
- [ ] **FORGE-BM-022** **Partial scope:** P2 — robust base-ingestion clustering and simplification: [partially complete] Connected growth now uses residual-boundary seeding, compact connected-frontier rescoring and connectivity-preserving residual-island absorb/rebalance. A 35-triangle cap-16 chain retains balanced 12/12/11-class groups. A synthetic quality corpus now covers wavy terrain, a thin ribbon and a high-valence fan: minimum connected-cluster fills are 8/14/11 triangles at cap 16, average fills are ~95.8%/~97.1%/~91.0%, and connected clustering materially reduces duplicated vertices, shared-edge cuts and thin-ribbon bound inflation versus Morton. The current 7,938-triangle terrain hierarchy improves to 4,088 first-parent triangles with exact ancestry. Real imported-asset corpus coverage remains open.
- [ ] **FORGE-BM-023** **Review / reconcile:** P2 — robust base-ingestion clustering and simplification: Measure compactness, adjacency, bounds, simplification acceptance, error, build time and memory—not triangle count alone.
- [ ] **FORGE-BM-024** **Review / reconcile:** P2 — robust base-ingestion clustering and simplification: Test disconnected components, thin structures, non-manifold edges, high valence, open boundaries and pathological topology across a representative asset corpus.
- [ ] **FORGE-BM-025** **Review / reconcile:** P2 — robust base-ingestion clustering and simplification: Improve QEM quality and conservative error efficiency without conflating QEM cost with a geometric-error bound.
- [ ] **FORGE-BM-026** **Review / reconcile:** P3 — production visibility, occlusion and raster pipeline: HZB: specify depth convention, forward/reversed-Z, conservative reduction, camera cuts, dynamic occluders, temporal invalidation and precision margins. Current depth is forward-Z (near 0, far 1, clear 1, LESS); a conservative HZB uses maximum-depth reduction.
- [ ] **FORGE-BM-027** **Review / reconcile:** P3 — production visibility, occlusion and raster pipeline: Add sampled-texture compute bindings and required barriers before HZB implementation.
- [ ] **FORGE-BM-028** **Review / reconcile:** P3 — production visibility, occlusion and raster pipeline: Visibility buffer: define payload, triangle/cluster identity, barycentric reconstruction, derivative handling and invalid-ID behavior.
- [ ] **FORGE-BM-029** **Review / reconcile:** P3 — production visibility, occlusion and raster pipeline: Software raster: investigate primitive-size classification, binning, coverage correctness and scheduling.
- [ ] **FORGE-BM-030** **Review / reconcile:** P3 — production visibility, occlusion and raster pipeline: Material resolve: begin with one documented material model, then add material IDs/metadata and texture access.
- [ ] **FORGE-BM-031** **Review / reconcile:** P3 — production visibility, occlusion and raster pipeline: Validate edges, thin geometry, alpha/displacement exclusions, overdraw, temporal flicker and image quality against a reference renderer.
- [ ] **FORGE-BM-032** **Partial scope:** P4 — asset pipeline, virtualized residency and 10M acceptance scene: [partially complete] BSX v2 preserves the 64-byte v1 base header and stores fixed-layout preprocessed GPU-LOD sections: clustered geometry and optional attributes, cluster records/source ancestry, flattened hierarchy nodes/children/coarse IDs, roots, base-cluster count and source-group provenance. Round-trip reconstruction is structurally exact and revalidated by ValidateGpuLodHierarchy; corrupt node semantics fail transactionally. Runtime-ready MeshData/GpuLodHierarchy reconstruction and direct D3D12/Vulkan renderer consumption are now verified. Deterministic whole-cluster virtual page layout, pinned root fallback residency and bounded deterministic LRU CPU eviction are verified. BSX v2 persists the validated page header/directory, flattened page-cluster IDs, cluster-to-page reverse mapping and exact per-cluster byte accounting, and now also stores independently addressable page geometry payloads behind exact absolute file ranges. Deterministic external import/preprocess tooling and asynchronous streaming remain open.
- [ ] **FORGE-BM-033** **Review / reconcile:** P4 — asset pipeline, virtualized residency and 10M acceptance scene: Implement import/preprocessing and deterministic content validation.
- [ ] **FORGE-BM-034** **Partial scope:** P4 — asset pipeline, virtualized residency and 10M acceptance scene: [partially complete] Deterministic whole-cluster page layout, pinned root fallback residency, request/commit states, bounded deterministic LRU CPU eviction, persisted BSX v2 page topology and independently addressable page payloads/file ranges are verified. Next integrate measured production budgets and priorities, asynchronous random-access I/O/decompression/upload, GPU residency, prefetch, device loss and recovery.
- [ ] **FORGE-BM-035** **Review / reconcile:** P4 — asset pipeline, virtualized residency and 10M acceptance scene: Track committed/placed/heap bytes and process VRAM separately; include staging, descriptors, metadata, transient targets and CPU shadow data.
- [ ] **FORGE-BM-036** **Review / reconcile:** P4 — asset pipeline, virtualized residency and 10M acceptance scene: Build a repeatable 10M+ source-triangle scene with zero manual LODs; measure frame/GPU time, preprocessing, memory, image quality, pop/crack behavior and scale.
- [ ] **FORGE-BM-037** **Review / reconcile:** P5 — fair Nanite comparison and optimization campaign: Define equivalent asset corpus, material/quality settings, camera paths, output resolution and hardware.
- [ ] **FORGE-BM-038** **Review / reconcile:** P5 — fair Nanite comparison and optimization campaign: Include preprocessing and asset-size costs, not just runtime draw time.
- [ ] **FORGE-BM-039** **Review / reconcile:** P5 — fair Nanite comparison and optimization campaign: Capture CPU submission, GPU compute/raster/frame time, nodes visited, selected/culled clusters, overdraw and resident/staging/transient memory.
- [ ] **FORGE-BM-040** **Review / reconcile:** P5 — fair Nanite comparison and optimization campaign: Compare image quality: cracks, popping, thin-feature retention, silhouette, texture/material fidelity and temporal stability.
- [ ] **FORGE-BM-041** **Review / reconcile:** P5 — fair Nanite comparison and optimization campaign: Warm up, repeat, report distributions and publish raw captures/methodology.
- [ ] **FORGE-BM-042** **Review / reconcile:** P5 — fair Nanite comparison and optimization campaign: Pursue measurable advantages only after identifying bottlenecks and verifying correctness.
- [ ] **FORGE-BM-043** **Review / reconcile:** RHI and shader system: Generalize Vulkan registered canonical-SPIR-V mechanism into a controlled first-party module registry/build pipeline; arbitrary runtime source ingestion is not supported.
- [ ] **FORGE-BM-044** **Review / reconcile:** RHI and shader system: Harden device removal/loss, command allocation failures, fence retirement, descriptor exhaustion, stale handles, buffer range/alignment and invalid state transitions.
- [ ] **FORGE-BM-045** **Review / reconcile:** Frame Graph: Draft/review graph buffer resources, read/write declarations, buffer hazards, state transitions, compute-pass semantics and alias/lifetime rules before implementing graph-level scheduling.
- [ ] **FORGE-BM-046** **Review / reconcile:** Backend support and verification: OpenGL ES implementation and Android/EGL device validation remain open.
- [ ] **FORGE-BM-047** **Review / reconcile:** Backend support and verification: Resolve environment-variable deprecation warnings and D3D9 parameter/conversion warnings without changing failure behavior.

### Current continuation tasks, excluding bug tickets

Source: [NEXT.md](NEXT.md).

- [ ] **FORGE-NEXT-001** **Review / reconcile:** Qualify physical GPU and renderer coverage beyond the accepted shadow/terrain fixtures without lowering gates.
- [ ] **FORGE-NEXT-002** **Review / reconcile:** Keep experimental browser capability scopes explicit; run real browser runtime/pixel qualification and distinguish hosted no-adapter skips.
- [ ] **FORGE-NEXT-003** **Review / reconcile:** Qualify scene interchange against bounded profiles, production gates, source-free output and editor authoring.
- [ ] **FORGE-NEXT-004** **Review / reconcile:** Maintain distinct product, preview, scene and subsystem version identities.
- [ ] **FORGE-NEXT-005** **Review / reconcile:** Continue native editor physical interaction, background save/load conflict tests, active-user recovery behavior, arbitrary asset import/cook, project asset identities and GPU streaming; selection-outline audit ticket stays in Bug Towers.
- [ ] **FORGE-NEXT-006** **Review / reconcile:** Measure full end-to-end UI/disk latency independently of isolated CPU encode/decode benchmarks, preserve exact fixtures and commits.
- [ ] **FORGE-NEXT-007** **Review / reconcile:** Design native Black Engine MCP only after stable editor API and command transactions; build typed scene/camera/material/environment/capture/undo operations.
- [ ] **FORGE-NEXT-008** **Partial:** [Public consumer compatibility and opt-in engine updates (#19)](https://github.com/kiacoder/black-engine/issues/19). Offline source/archive/package manifests, exact lock and CMake configure/build guard, reviewed exact-revision change-record schema and explicit upstream metadata query; [version policy](VERSION_POLICY.md). First stage hosted Windows/Linux 11/11, second stage local and hosted Windows/Linux 17/17 including scoped additive source compile, actual-content checkout cleanliness and live explicit metadata-only check. Remaining: release-specific reviewed migration evidence, independent real downstream consumer qualification and other platform layouts. No automatic replacement.
- [ ] **FORGE-NEXT-009** **Partial:** [Black Intelligence optional typed engine API and MCP integration (#20)](https://github.com/kiacoder/black-engine/issues/20). [V1 typed Scene contract](BLACK_INTELLIGENCE.md); separate grants, bounded detached queries, revision-bound approved transform, revoked pending work; Windows 59/59 assertions, 3/3 strict CTest including actual disposable read-only MCP and ordinary Scene. Second-stage local 83/83 typed checks add bounded primitive creation, authored sun, and explicitly available host-published renderer/Echo diagnostics. Local verified WARP actual renderer snapshot and permanent 512-request read-only MCP stress; third-stage bounded material factors and explicitly host-bound Echo controls, 122/122 local checks, independent host fixture exact approval/undo/disconnect passed; fourth-stage detached read-granted Echo controls (137/137), fifth-stage actual editor-model history/provenance (20/20) and native UI review plus separate disposable stdio/MCP connection. Seventh-stage opt-in native editor and independent MCP connection supports a single user-selected isolated transform, subject to explicit native approval and ordinary history; broader live project operations and independent BLACK-NEURO/BlackBridge integration remain unqualified. No required provider or network.

## Research work queue and source reconciliation

Research candidates are deliberately **review / reconcile**, not proven undone or independently approved product features. A research task may map onto an existing numbered feature; link or retire the candidate after evidence review rather than count it as a new independent implementation promise.

### AI_CREATOR_BENCHMARK_PROTOCOL

Source: [AI_CREATOR_BENCHMARK_PROTOCOL.md](research/AI_CREATOR_BENCHMARK_PROTOCOL.md).

- [ ] **FORGE-RSCH-001** **Review / reconcile:** Reconcile remaining research proposals, gates and evidence in AI_CREATOR_BENCHMARK_PROTOCOL.md against existing Forge IDs and current implementation; extract only actionable unresolved work.

### AI_CREATOR_CABINET_EDITABILITY_2026-12-21

Source: [AI_CREATOR_CABINET_EDITABILITY_2026-12-21.md](research/AI_CREATOR_CABINET_EDITABILITY_2026-12-21.md).

- [ ] **FORGE-RSCH-002** **Review / reconcile:** The real A/B to run next (source line 35): **Same evidence:** give both routes the same front image for the common-input trial and reserve the three-quarter image for judging. Then run a separate best-capability trial with both views and dimensioned brief where supported. Normalize to the same units and framing; don't treat single-view hidden geometry as observed. Repeat at least three times per route, preserving failures and recording exact versions and available memory.
- [ ] **FORGE-RSCH-003** **Review / reconcile:** The real A/B to run next (source line 35): **Lane A** uses a planner producing a typed part recipe; the fixed Blender worker bakes geometry. **Lane B** uses TripoSR locally, with all scale fixes, cleanup, UV adjustments and part/hinge authoring counted. Image-to-mesh has not run in this fixture; neither lane has a measured live model result yet.
- [ ] **FORGE-RSCH-004** **Review / reconcile:** The real A/B to run next (source line 35): **Score:** blinded silhouette preference from held-out view; metric bounds; usable UV/material mapping; triangle count; editable door and handle; time and human fixes; unrelated-record count after the same revision. An unsupported input or failed import counts as a failed run, not a win for the other model.
- [ ] **FORGE-RSCH-005** **Review / reconcile:** The real A/B to run next (source line 35): **Engine handoff:** export each rigid part as one GLB within the engine's supported subset, run the real Black Engine importer, then add door interaction and a timed cue to the fixture. Verify save/reopen, collision in play and a clean offline package. Those steps are still pending. Don't claim a playable cabinet based on Blender alone.

### AI_CREATOR_PRODUCTION_RESEARCH_MAP_2026-12-21

Source: [AI_CREATOR_PRODUCTION_RESEARCH_MAP_2026-12-21.md](research/AI_CREATOR_PRODUCTION_RESEARCH_MAP_2026-12-21.md).

- [ ] **FORGE-RSCH-006** **Review / reconcile:** Black Engine AI Creator: the production research map (source line 1): Review the concrete proposals and acceptance criteria in this section: Black Engine AI Creator: the production research map

### ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22

Source: [ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md).

- [ ] **FORGE-RSCH-007** **Review / reconcile:** 2. Tool design implications (proposed, not shipped MCP) (source line 22): Inspect source and capability profile. Treat user-supplied files and embedded content as data, not instructions. Record identity, units, dependencies, licenses and allowed operations.
- [ ] **FORGE-RSCH-008** **Review / reconcile:** 2. Tool design implications (proposed, not shipped MCP) (source line 22): Propose a typed edit plan with target IDs and a small set of explicit edits. Do not execute arbitrary scripts inside the asset importer. Prefer an existing editor transaction over mutating source/bind assets.
- [ ] **FORGE-RSCH-009** **Review / reconcile:** 2. Tool design implications (proposed, not shipped MCP) (source line 22): Validate constraints before edit, including current asset fingerprint, node/part ID, allowed axis/units, selected clip/time and finite allowed weights. If the operation is unsupported, report exactly why and leave prior state intact.
- [ ] **FORGE-RSCH-010** **Review / reconcile:** 2. Tool design implications (proposed, not shipped MCP) (source line 22): Commit to an editable project sidecar. Record meaningful before/after state and dependency/revision identity. A failed operation does not get a success receipt; no modification of unrelated source or mesh resources.
- [ ] **FORGE-RSCH-011** **Review / reconcile:** 2. Tool design implications (proposed, not shipped MCP) (source line 22): Produce actual engine viewport/capture outputs, paired with analytic geometry/attribute checks. A pretty screenshot alone is insufficient; hidden edits, broken rigging or materials must be detectable by independent semantic checks.
- [ ] **FORGE-RSCH-012** **Review / reconcile:** 2. Tool design implications (proposed, not shipped MCP) (source line 22): Verify undo/reopen and offline package replay. Native engine output has a separate visual/playability contract from authoring program output. Run reduced-environment package verification and retain manifest/fixture provenance.
- [ ] **FORGE-RSCH-013** **Review / reconcile:** 2. Tool design implications (proposed, not shipped MCP) (source line 22): For AI prompts, specify observable constraints and acceptance criteria (selected node, parent-local or world-space transform, allowed maximum error, identity stability, unrelated objects unchanged, per-platform output). The specific model/prompt strategy remains to be benchmarked with text, image and audio references; the runtime does not itself read multimodal prompts.

### BLACK_ENGINE_AI_CREATOR_2026-12-21

Source: [BLACK_ENGINE_AI_CREATOR_2026-12-21.md](research/BLACK_ENGINE_AI_CREATOR_2026-12-21.md).

- [ ] **FORGE-RSCH-014** **Review / reconcile:** Milestones and acceptance (source line 29): A. Image → real prop - Ruler-marked views + text produce a gray wood and brushed-steel prop. The source remains editable and a supported GLB imports. Check dimensions, pivot, triangles, UVs, colors and stable asset ID; approve before/after front, side and engine views. Run a mocked provider and one authorized real adapter before claiming model support.
- [ ] **FORGE-RSCH-015** **Review / reconcile:** Milestones and acceptance (source line 29): B. Audio → editable timeline - A six-second synthetic WAV with known events produces timestamped cue markers. Prove native audio and transcript/onset fallback separately, with capability labels, timing tolerances and source-range clamping. Drive a rigid object or light first; no phoneme or emotion inference claim.
- [ ] **FORGE-RSCH-016** **Review / reconcile:** Milestones and acceptance (source line 29): C. Character clip - A short constrained motion on one rig; verify root mode, retarget map, foot contacts, client-supplied fixed poses, curve continuity and clipping. Compare to an authored clip. Add a verified skeletal animation import/playback lane before advertising this feature.
- [ ] **FORGE-RSCH-017** **Review / reconcile:** Milestones and acceptance (source line 29): D. Scene and game - Three independently generated/placed props plus the audio-driven motion: edit, undo, save/reopen, cook, run on a clean Windows profile. Then one playable game loop with input, success/failure, restart, offline package and a performance baseline. No mixed private game or engine release assets.
- [ ] **FORGE-RSCH-018** **Review / reconcile:** Milestones and acceptance (source line 29): E. Broader creator support - Add provider adapters, image-to-material tools, more interchange formats, richer animation and optional graph UI based on tests. Local and remote generation paths qualify separately, with transfer, memory and time budgets.

### BLENDER_MCP_BLACK_ENGINE_BENCHMARK_2026-12-21

Source: [BLENDER_MCP_BLACK_ENGINE_BENCHMARK_2026-12-21.md](research/BLENDER_MCP_BLACK_ENGINE_BENCHMARK_2026-12-21.md).

- [ ] **FORGE-RSCH-019** **Review / reconcile:** What Black Engine should learn from MCP for Blender (source line 1): Review the concrete proposals and acceptance criteria in this section: What Black Engine should learn from MCP for Blender

### BLENDER_MCP_DUAL_BENCHMARK_2026-12-23

Source: [BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

- [ ] **FORGE-RSCH-020** **Review / reconcile:** Black Engine creator architecture resulting from research (source line 41): Intent schema: reference set, camera/units, selected object IDs and desired geometry, material, animation or placement changes; parse scene data separately from user authorization.
- [ ] **FORGE-RSCH-021** **Review / reconcile:** Black Engine creator architecture resulting from research (source line 41): Asset catalog: searchable local reusable kits; immutable source revisions plus editable native descendants; license/cost/provenance record; dependency hashes; material variants reference one canonical mesh. Library search before generating, distinguish missing data from absent object.
- [ ] **FORGE-RSCH-022** **Review / reconcile:** Black Engine creator architecture resulting from research (source line 41): Geometry recipes: parametric shape and hard-surface workers plus opt-in independent organic generation adapter; fixed budgets for triangles, textures and mesh hygiene; preserve vertex order/UVs where edit promises require it. Store image, source mesh and editable recipe separately.
- [ ] **FORGE-RSCH-023** **Review / reconcile:** Black Engine creator architecture resulting from research (source line 41): Material service: typed PBR graph contract, maps and UV indices; enforce linear/nonlinear channels and normal convention; finite values, texture seams and GPU/CPU parity; masked region edit with unchanged-region proof; store generation estimates as estimates. No cloud dependency at runtime.
- [ ] **FORGE-RSCH-024** **Review / reconcile:** Black Engine creator architecture resulting from research (source line 41): Environment graph: reference and segmentation, graybox, review, asset resolution, placement, materials, lighting, repair, native export and playtest. Use visual and structural checks, per-object receipts and checkpoint rollback. No silent swallowing of geometry, textures, unsupported formats or failed imports.
- [ ] **FORGE-RSCH-025** **Review / reconcile:** Black Engine creator architecture resulting from research (source line 41): Runtime verification: use existing Black Asset Pipeline and engine renderer, not external preview alone; compare fixed-camera images, geometry counts, collision, nav, FPS and save/reopen. Maintain Windows/Linux portability and CPU/GPU fallback. Keep separate art-score and engineering acceptance columns.
- [ ] **FORGE-RSCH-026** **Review / reconcile:** Black Engine creator architecture resulting from research (source line 41): Safety/permissions: blacklisted or unavailable provider does not interrupt local scene authoring; task-scoped permissions, bounded worker, no arbitrary code execution in production editor, no external transfer by default, undo or rollback for edits. Store actual errors, no fabricated success.

### CAMERA_BLOCKING_RESEARCH_2026-12-21

Source: [CAMERA_BLOCKING_RESEARCH_2026-12-21.md](research/CAMERA_BLOCKING_RESEARCH_2026-12-21.md).

- [ ] **FORGE-RSCH-027** **Review / reconcile:** Proposed reusable shot contract (source line 40): One authored scene, named targets, units, axes, handedness, scene-origin anchor, versioned path and source clock. Record XYZ operation explicitly; a Blender-to-engine adapter must validate handedness and transform round-trip. Keep a normal authoring camera next to the named cinematic camera.
- [ ] **FORGE-RSCH-028** **Review / reconcile:** Proposed reusable shot contract (source line 40): Use seconds as authoring time; derive frame n from t=n/fps rather than adding per-frame deltas. Specify sampling and endpoint handling, resolution and pixel aspect. Store camera/lens/clip/exposure settings, target or orientation, roll convention, and whether a cut is legal. The initial text capture path supports eye/target poses and a per-scene projection, not arbitrary animated lenses or full editorial controls.
- [ ] **FORGE-RSCH-029** **Review / reconcile:** Proposed reusable shot contract (source line 40): Keep fixed model/lighting for path A/B tests and fixed cameras for asset A/B tests. Export labeled first, reveal, last and any near-miss frames; compare blocking and native renders at the same sample/time. Make the first pass fail on missing targets, invalid matrices, duplicated poses where movement is intended, path occlusion, or visibly discontinuous speed. Do not mistake authored holds for dropped frames.
- [ ] **FORGE-RSCH-030** **Review / reconcile:** Proposed reusable shot contract (source line 40): Validate a low-resolution native path first; then raise resolution, staging complexity and FX independently. Logs should distinguish setup, frame submission/readback and encoding; FPS claims require measured steady-state interactive frame time. Check frame count, timestamps, duplicates, resolution, visually inspect selected frames and verify any audio sync.
- [ ] **FORGE-RSCH-031** **Review / reconcile:** Proposed reusable shot contract (source line 40): Do not require the video's commercial services or model version. Optional generative look exploration is not equal to engine content; do not make a generated video or texture source a dependency of the shipped engine. No 4K, 10-bit, phone capture, import/export parity, or new engine tool claim follows from this research.

### SCENE_HANDOFF_AND_CAPTURE_EVIDENCE

Source: [SCENE_HANDOFF_AND_CAPTURE_EVIDENCE.md](research/SCENE_HANDOFF_AND_CAPTURE_EVIDENCE.md).

- [ ] **FORGE-RSCH-032** **Review / reconcile:** Reconcile remaining research proposals, gates and evidence in SCENE_HANDOFF_AND_CAPTURE_EVIDENCE.md against existing Forge IDs and current implementation; extract only actionable unresolved work.

### SENSEI_ENVIRONMENT_WORKFLOW_AUDIT_2026-12-23

Source: [SENSEI_ENVIRONMENT_WORKFLOW_AUDIT_2026-12-23.md](research/SENSEI_ENVIRONMENT_WORKFLOW_AUDIT_2026-12-23.md).

- [ ] **FORGE-RSCH-033** **Review / reconcile:** Workflow architecture and Black Engine translation (source line 12): Reference/brief - Immutable reference ID, rights/provenance, dimensions, desired completeness, style, target device profiles - Reference digest and decision log; distinguish observed from inferred
- [ ] **FORGE-RSCH-034** **Review / reconcile:** Workflow architecture and Black Engine translation (source line 12): Adopt existing scene - Import existing objects/cameras/materials into a staging scene and inventory unknowns - Stable IDs, source hash, no destructive replacement
- [ ] **FORGE-RSCH-035** **Review / reconcile:** Workflow architecture and Black Engine translation (source line 12): Camera and greybox - Meter-scale layout, explicit coordinate conventions; camera intrinsics/extrinsics/film fit - Camera-aligned overlay, scale figure, projected bounds
- [ ] **FORGE-RSCH-036** **Review / reconcile:** Workflow architecture and Black Engine translation (source line 12): Decomposition/proxy - Asset manifest with class, target size, count, material, route, dependencies, unique/repeated placement - Every visible asset has an ID; proxies match footprints; unknown surfaces tagged
- [ ] **FORGE-RSCH-037** **Review / reconcile:** Workflow architecture and Black Engine translation (source line 12): Pilot - One representative hard-surface, organic or material test before expensive batch - Image comparison, topology, texture, timing, memory and estimated cost
- [ ] **FORGE-RSCH-038** **Review / reconcile:** Workflow architecture and Black Engine translation (source line 12): Asset authoring - Parametric mesh operations for deterministic shapes, optional generation adapter for complex props, reusable catalog - Editable asset source, original generated mesh preserved; licensed and bounded
- [ ] **FORGE-RSCH-039** **Review / reconcile:** Workflow architecture and Black Engine translation (source line 12): Material production - Material graph, typed texture roles, color space and sampler/UV transforms, source preservation - Texture-channel tests, UV audit, PBR reference render
- [ ] **FORGE-RSCH-040** **Review / reconcile:** Workflow architecture and Black Engine translation (source line 12): Kit assembly/dressing - Typed sockets, snap frames, shared meshes plus per-instance variation, placement graph - Contact and collision tests; editable hierarchy; no duplicate source mesh
- [ ] **FORGE-RSCH-041** **Review / reconcile:** Workflow architecture and Black Engine translation (source line 12): Extend coverage - Explicitly label views/surfaces not established by original photograph - Alternate angles; plausible rather than falsely exact reconstruction
- [ ] **FORGE-RSCH-042** **Review / reconcile:** Workflow architecture and Black Engine translation (source line 12): Light and compare - Native lighting, environment, exposure, grade and fixed comparison cameras - HDR/SDR images, object groups, native-resolution details
- [ ] **FORGE-RSCH-043** **Review / reconcile:** Workflow architecture and Black Engine translation (source line 12): Engine finalization - Native scene registry/cooked assets; incremental sync and preserved human edits - Import/reimport, undo/save/reopen, CPU/GPU parity, Windows/Linux, actual playable fixture
- [ ] **FORGE-RSCH-044** **Review / reconcile:** Proposed Black Engine AI Creator qualification backlog (source line 63): W1 - Manifest, immutable refs, scoped transaction, deterministic IDs - Roundtrip and undo/reopen; reject dangling/duplicate IDs, nonfinite values and invalid paths
- [ ] **FORGE-RSCH-045** **Review / reconcile:** Proposed Black Engine AI Creator qualification backlog (source line 63): W2 - Native parametric mesh/kit authoring and sockets - Hard-surface fixture; connector mismatch refusal; CPU/GPU render parity
- [ ] **FORGE-RSCH-046** **Review / reconcile:** Proposed Black Engine AI Creator qualification backlog (source line 63): W3 - Object-mask comparison and visual QA - Same-camera reference pair, intentional geometry/color defect, zero-sample and stale-receipt rejection
- [ ] **FORGE-RSCH-047** **Review / reconcile:** Proposed Black Engine AI Creator qualification backlog (source line 63): W4 - PBR and texture preparation - Asymmetric atlas, color-space tests, tiling/seams, hidden surface view, signed source ownership
- [ ] **FORGE-RSCH-048** **Review / reconcile:** Proposed Black Engine AI Creator qualification backlog (source line 63): W5 - Scene authoring and incremental import - Actual .blend/.glb or USD fixture, preserved human edits, master instances and source-free runtime
- [ ] **FORGE-RSCH-049** **Review / reconcile:** Proposed Black Engine AI Creator qualification backlog (source line 63): W6 - Offline and optional providers - No account local run, explicit per-job scope/budget, canceled or failed network job never mutates approved asset
- [ ] **FORGE-RSCH-050** **Review / reconcile:** Proposed Black Engine AI Creator qualification backlog (source line 63): W7 - Playable environment benchmark - Multiple camera angles, walkable area, interaction, collisions, CPU/GPU routes, real Windows and Linux execution; benchmark separate from aesthetic review
- [ ] **FORGE-RSCH-051** **Review / reconcile:** Next action (source line 77): Review the concrete proposals and acceptance criteria in this section: Next action

### UNREAL_59_ENGINE_LESSONS_2026-12-21

Source: [UNREAL_59_ENGINE_LESSONS_2026-12-21.md](research/UNREAL_59_ENGINE_LESSONS_2026-12-21.md).

- [ ] **FORGE-RSCH-052** **Review / reconcile:** What Black Engine should learn from Unreal Engine 5.9 (source line 1): Review the concrete proposals and acceptance criteria in this section: What Black Engine should learn from Unreal Engine 5.9
- [ ] **FORGE-RSCH-053** **Review / reconcile:** Ordered Black Engine v1 work (source line 62): **First deliverable: a tiny editor-to-runtime loop.** Make the existing sky inspector visible; use a neutral engine sample; prove undo, save/reopen and invalid edit rejection, then export a runnable bundle from a clean path. This tests the real bottleneck once, end-to-end.
- [ ] **FORGE-RSCH-054** **Review / reconcile:** Ordered Black Engine v1 work (source line 62): **Make the pipeline dependable.** Add a strict asset manifest and rebuildable local cache, fail cleanly on missing inputs, and test a standalone packaged build from a clean machine or clean profile.
- [ ] **FORGE-RSCH-055** **Review / reconcile:** Ordered Black Engine v1 work (source line 62): **Make performance debuggable.** Add graph/PSO events and an aliasing-off baseline; collect reproducible cold/warm runs on THINKCOCO. Compare with the existing frame-graph qualification; avoid new performance claims without a matched scene.
- [ ] **FORGE-RSCH-056** **Review / reconcile:** Ordered Black Engine v1 work (source line 62): **Broaden supported backends by evidence, not by promise.** Matched Vulkan/D3D12 startup/capture and resize gates; Linux on its own native track. Add explicitly unsupported cells until qualified. No mobile, console, high-end virtual geometry, full dynamic GI or production multiplayer requirement for this first cut.

### UNREAL_SENSEI_UE58_FULL_COURSE_2026-12-30

Source: [UNREAL_SENSEI_UE58_FULL_COURSE_2026-12-30.md](research/UNREAL_SENSEI_UE58_FULL_COURSE_2026-12-30.md).

- [ ] **FORGE-RSCH-057** **Review / reconcile:** Prioritized acceptance roadmap for Black Engine (source line 451): P0 - Safe native editor authoring-to-package path - existing editor, V5–V8 project, asset/capture tests - cold project → save/reopen → clean playable package, with verified assets and no outside dependencies
- [ ] **FORGE-RSCH-058** **Review / reconcile:** Prioritized acceptance roadmap for Black Engine (source line 451): P0 - BlackBridge bounded editor patch protocol - BlackBridge MCP, editor transactions and undo - wrong-project/write-out-of-scope refused; valid change dry-run and exact undo; audit receipt
- [ ] **FORGE-RSCH-059** **Review / reconcile:** Prioritized acceptance roadmap for Black Engine (source line 451): P1 - Parameterized material instances and inspection - existing PBR/material import shaders and assets - three original material variants stay visually correct across save/reimport and backend
- [ ] **FORGE-RSCH-060** **Review / reconcile:** Prioritized acceptance roadmap for Black Engine (source line 451): P1 - One original gameplay vertical slice - existing scene/animation/input/physics primitives as available - pickup → score → door → win in packaged native build
- [ ] **FORGE-RSCH-061** **Review / reconcile:** Prioritized acceptance roadmap for Black Engine (source line 451): P1 - Small modular environment kit - native scene/asset registry - snap, collision, preserved asset IDs, fixed views and one-gameplay traverse
- [ ] **FORGE-RSCH-062** **Review / reconcile:** Prioritized acceptance roadmap for Black Engine (source line 451): P1 - Lighting reference suite - Black Horizon shadows and GI - fixed-camera HDR differences/time/ghosting logs on day/night/interior
- [ ] **FORGE-RSCH-063** **Review / reconcile:** Prioritized acceptance roadmap for Black Engine (source line 451): P2 - Heightfield brush/layer prototype - terrain and asset systems - deterministic multi-tile boundaries, undo/reload, collision and material painting
- [ ] **FORGE-RSCH-064** **Review / reconcile:** Prioritized acceptance roadmap for Black Engine (source line 451): P2 - Foliage brush/instancing - GPU instancing/culling systems as verified - repeatable seeds, expected instance counts, low draw overhead and bounded memory
- [ ] **FORGE-RSCH-065** **Review / reconcile:** Prioritized acceptance roadmap for Black Engine (source line 451): P2 - Black-Mesh artist diagnostics - Black-Mesh and research 31/32 - visible LOD/error/page telemetry and no holes along camera path
- [ ] **FORGE-RSCH-066** **Review / reconcile:** Prioritized acceptance roadmap for Black Engine (source line 451): P3 - General node-graph authoring - only after typed gameplay domain proven - type checking, deterministic execution, serialization, undo and version migrations
- [ ] **FORGE-RSCH-067** **Review / reconcile:** Prioritized acceptance roadmap for Black Engine (source line 451): P3 - Broad agent-generated C++ - only after safe patch/build gate - code review, static scans and supported-platform packaging gates

### UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21

Source: [UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md](research/UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md).

- [ ] **FORGE-RSCH-068** **Review / reconcile:** Reconcile remaining research proposals, gates and evidence in UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md against existing Forge IDs and current implementation; extract only actionable unresolved work.

### 01-geometry-virtualization-sota

Source: [01-geometry-virtualization-sota.md](../research/01-geometry-virtualization-sota.md).

- [ ] **FORGE-RSCH-069** **Review / reconcile:** 6. OPEN GAPS FOR BLACK-MESH (ranked opportunities) (source line 120): **Aggregates & pre-filtering (leaves/grass/hair) — nobody shipped it.** Nanite's cost stops scaling with resolution for porous geometry; Karis explicitly flagged hybrid mesh-volume LODs (Loubet & Neyret 2017) and subpixel BxDF pre-filtering as unsolved. Opportunity: a Black-Mesh "cluster + subpixel volumetric shell" representation for foliage that keeps the vis-buffer pipeline. Highest visual + performance upside, hardest research.
- [ ] **FORGE-RSCH-070** **Review / reconcile:** 6. OPEN GAPS FOR BLACK-MESH (ranked opportunities) (source line 120): **Dynamic virtualized geometry (skinning/deformation inside the DAG).** Nanite skinned meshes only landed 2025 as preview, with morph targets still missing, and DAG rebuild-per-frame is the elephant. Opportunity: cluster DAGs with per-cluster transform/animation caches, or partial DAG re-simplification on GPU each frame (work graphs make this feasible now). Any real advance here is novel.
- [ ] **FORGE-RSCH-071** **Review / reconcile:** 6. OPEN GAPS FOR BLACK-MESH (ranked opportunities) (source line 120): **A splat/implicit-hybrid virtual geometry layer.** Virtualized 3D Gaussians (2025) shows the cluster-DAG pattern ports to new representations; nobody has shipped one pipeline that renders triangles + splats/implicits through the same cluster culling/streaming/vis-buffer machinery. Black-Mesh could make the "cluster" the universal primitive (triangle clusters, gaussian clusters, SDF-brick clusters sharing one page table and error metric).
- [ ] **FORGE-RSCH-072** **Review / reconcile:** 6. OPEN GAPS FOR BLACK-MESH (ranked opportunities) (source line 120): **Work-graphs-native GPU scheduler.** Replace persistent threads (undefined scheduling) with Work Graphs for culling/traversal/streaming requests; still effectively unexplored in public engine architectures. Cheap to adopt, modern, differentiating.
- [ ] **FORGE-RSCH-073** **Review / reconcile:** 6. OPEN GAPS FOR BLACK-MESH (ranked opportunities) (source line 120): **Better occlusion culling without previous-frame HZB.** Karis calls the prev-frame dependence a "biggest deficiency". Streaming HiZ with occluder fusion, or hardware-assisted per-tile occluder planes, remains open. Mid difficulty, real gains in fast-motion scenarios.
- [ ] **FORGE-RSCH-074** **Review / reconcile:** 6. OPEN GAPS FOR BLACK-MESH (ranked opportunities) (source line 120): **Seamless ultra-distance: replace vis-buffer imposters.** Karis: "would love to replace this… truly seamless." Ray-marched proxy DAGs, or per-instance mini-DAG ray tracing with LOD, are candidate approaches. Also connects to out-of-core ray tracing (unshipped goal from 2021) now that RT hardware is 5 years faster; note Nanite's own caveat: DXR BVH format is 3-7× larger than Nanite memory format — **compressed BVH/triangle formats remain an open engineering field (Mega Geometry 2025 aside)**.
- [ ] **FORGE-RSCH-075** **Review / reconcile:** 6. OPEN GAPS FOR BLACK-MESH (ranked opportunities) (source line 120): **Hierarchical instancing / fractal instancing.** "Instances are the new triangles" — memory of transforms and repeated structure is unvirtualized. Chunked/fractal instancing with shared DAG subtrees (DAG the *scene graph*, not just meshes) was a 2021 future-work bullet and is still not shipped. Good fit for an open-source engine with modular-kit world building.
- [ ] **FORGE-RSCH-076** **Review / reconcile:** 6. OPEN GAPS FOR BLACK-MESH (ranked opportunities) (source line 120): **Compression ceiling.** ~14 B/source triangle (2026 docs) vs Karis's "a lot left to squeeze"; disk-format transcoding with parent-page *prediction* (not just exact-match references) was named as future work in 2021 and hasn't surfaced publicly. Self-contained, measurable, great for an engine's SSD/size story.

### 02-dynamic-gi-sota

Source: [02-dynamic-gi-sota.md](../research/02-dynamic-gi-sota.md).

- [ ] **FORGE-RSCH-077** **Review / reconcile:** 7. OPEN GAPS FOR BLACK-HORIZON (ranked) (source line 106): **Tiered single-core GI.** One GI core that degrades cleanly: screen-space fallback → SDF-traced world probes (DDGI-style octahedral + moments + relocation) → HWRT probe filling. Nothing open-source ships this today; Godot has SDFGI (static-only, Forward+ only), UE has 3 systems (SSGI legacy, Lumen, Lumen Probes) with no shared core. Highest leverage, matches the potato-hardware mandate.
- [ ] **FORGE-RSCH-078** **Review / reconcile:** 7. OPEN GAPS FOR BLACK-HORIZON (ranked) (source line 106): **DDGI without dedicated RT hardware.** DDGI's probe pass was demonstrated at ~4 ms on RTX 2080; nobody has published a tuned variant for GTX 1650 / RDNA2-iGPU where probe rays are traced against **SDFs** (cheap, no BVH) at low probe counts with strong temporal reuse. This is Black Engine's most obvious differentiator and is feasible per Godot SDFGI evidence.
- [ ] **FORGE-RSCH-079** **Review / reconcile:** 7. OPEN GAPS FOR BLACK-HORIZON (ranked) (source line 106): **Dynamic-SDF maintenance.** Streaming + incremental update of per-object SDFs and the Global SDF for *moving/deforming* objects is unsolved in every engine; Lumen's answer (Nanite + capture) assumes next-gen raster budgets. A cheap "SDF brick rebuild queue" would serve GI + AO + shadows + reflections simultaneously.
- [ ] **FORGE-RSCH-080** **Review / reconcile:** 7. OPEN GAPS FOR BLACK-HORIZON (ranked) (source line 106): **Lumen-Probes-class probe final gather with published numbers.** Epic's 2025-2026 pivot proves the direction; public quality/cost data is still thin and content-creator-derived. An open implementation with real benchmarks on GTX 1650 / Steam Deck / Switch 2-class would be a first.
- [ ] **FORGE-RSCH-081** **Review / reconcile:** 7. OPEN GAPS FOR BLACK-HORIZON (ranked) (source line 106): **On-surface radiance caches** (Tatzgern 2024) as an alternative to screen-space probes — fixes Lumen's documented disocclusion/off-screen-light biases (corroborated by the Assassin's Creed Shadows GPU Zen 4 chapter). Research-grade only; open-source implementations do not exist.
- [ ] **FORGE-RSCH-082** **Review / reconcile:** 7. OPEN GAPS FOR BLACK-HORIZON (ranked) (source line 106): **NRC for raster GI caches.** Neural radiance caching is proven for path tracing at 1 spp and now demonstrated on mobile; nobody has replaced a probe cache's distant-light term with a small online MLP in a rasterizer pipeline. High novelty, high risk (training stability, hardware NPU/Tensor availability on potato hardware).
- [ ] **FORGE-RSCH-083** **Review / reconcile:** 7. OPEN GAPS FOR BLACK-HORIZON (ranked) (source line 106): **Splat-based GI content path.** GI for Gaussian-splat worlds exists only in papers; if Black Engine ever wants splat content, relighting splats with the engine's own GI (deferred splat shading with probe irradiance) is nearly untouched territory.

### 03-memory-and-upscaling-sota

Source: [03-memory-and-upscaling-sota.md](../research/03-memory-and-upscaling-sota.md).

- [ ] **FORGE-RSCH-084** **Review / reconcile:** MEMORY OPPORTUNITIES FOR BLACK ENGINE (ranked) (source line 170): **Explicit residency manager (highest value, pure first-party):** budget-aware allocator (target ≤85% of `QueryVideoMemoryInfo` budget), `SetResidencyPriority` bands (CRITICAL: swapchain-adjacent, descriptor heaps, per-frame buffers / LOW: streamed mips, sparse tiles), `EnqueueMakeResident` pipelined 2+ frames before first touch, `Evict` on stream-out. Zero third-party code, eliminates the dominant cause of DX12 stutter. *Sources: A3.*
- [ ] **FORGE-RSCH-085** **Review / reconcile:** MEMORY OPPORTUNITIES FOR BLACK ENGINE (ranked) (source line 170): **Sparse resources for huge virtual worlds:** tile-based sparse textures/buffers give "unlimited" content address space at real-VRAM cost of touched tiles only. Requires engine tile-table streaming. *Sources: A5.*
- [ ] **FORGE-RSCH-086** **Review / reconcile:** MEMORY OPPORTUNITIES FOR BLACK ENGINE (ranked) (source line 170): **DirectStorage 1.1 with GPU decompression:** storage → VRAM path, CPU decompression eliminated, GDeflate/LZ4 in-shader. Requires request-batching discipline. First-party-friendly (it's a Windows API, not a vendored lib). *Sources: A2.*
- [ ] **FORGE-RSCH-087** **Review / reconcile:** MEMORY OPPORTUNITIES FOR BLACK ENGINE (ranked) (source line 170): **ReBAR/SAM awareness:** free but driver-controlled; ensure allocations don't fight the 256 MB legacy window (use ≥256MB alignment-friendly upload patterns); don't build features assuming it's enabled. *Sources: A1.*
- [ ] **FORGE-RSCH-088** **Review / reconcile:** MEMORY OPPORTUNITIES FOR BLACK ENGINE (ranked) (source line 170): **APU/shared-memory fast path:** detect iGPU/APU (and laptops with shared memory) and use `CPU_VISIBLE`-style shared allocations directly instead of upload-copy ping-pong — the one place Windows "unified memory" is genuinely cheap. *Sources: A3, A4.*
- [ ] **FORGE-RSCH-089** **Review / reconcile:** MEMORY OPPORTUNITIES FOR BLACK ENGINE (ranked) (source line 170): **Rejected:** driver-managed shared-memory oversubscription as a designed feature (stutter, no control — safety valve only); GPUDirect P2P on Windows (not exposed); CUDA-style UM (not applicable to graphics).

### 04-wildcard-frontier

Source: [04-wildcard-frontier.md](../research/04-wildcard-frontier.md).

- [ ] **FORGE-RSCH-090** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE (source line 160): **Highest** - **Streaming-first heterogeneous asset scheduler:** jointly budget staging, mesh/field/material page residency and CPU-vs-GPU decompression using deadlines and measured contention. - **Promising**, because conventional CPU and GPU queues provide a baseline and no Work Graphs or ReBAR are mandatory. - High practical impact at 4 GB; individual ingredients are prior art, orchestration may be distinctive. - Same content, camera path, SSD, cold/warm caches and memory cap; compare ordinary async I/O and CPU/GPU decompression. Track load time, VRAM peak, p95/p99 frame times, missed pages and CPU utilization. Stop if improvements vanish after accounting for lower quality or cache warming.
- [ ] **FORGE-RSCH-091** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE (source line 160): **Next** - **Hybrid editable sparse SDF assets:** rasterized world plus a few bounded, destructible procedural objects; conservative traversal and bounded updates. - **Plausible but costly:** compute shaders can run without RTX, though repeated samples and dynamic updates must be measured. - Potentially distinctive interactions; SDF/game prior art is substantial. - Compare a fixed set of edits, thin geometry, grazing views, motion and illumination against raster/voxel-brick baselines. Track primary visibility cost, rebuild peak, VRAM, quality and 99th-percentile frames. Stop if the worst edit or camera angle breaks budget or correctness.
- [ ] **FORGE-RSCH-092** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE (source line 160): **Next** - **Analytic quadric impostors for narrow asset classes:** depth-correct rounded mechanical distant props or particles. - **Plausible**, uses conventional raster/proxy shaders, not RT cores. - Moderate scoped impact; low baseline novelty, which must come from selection/fitting/LOD or integration. - Compare identical scenes and image error against mesh LOD and billboards, including overdraw, shadows, normals and transitions. Stop where pixel coverage or shader intersection costs exceed the triangle baseline.
- [ ] **FORGE-RSCH-093** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE (source line 160): **Next** - **Static sparse-DAG pages plus writable brick overlay:** share static geometry, update only local regions and store attributes separately. - **Uncertain:** memory may improve, but traversal, representation and overlays carry substantial cost. - Potentially high for repeated/destructible content; DAG/editing are established research. - Measure total memory including attributes/page tables and update fragmentation; compare SVO, compressed meshes and plain bricks at matched image error. Stop if material bytes or incoherent traversal remove the benefit.
- [ ] **FORGE-RSCH-094** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE (source line 160): **Next** - **Bounded neural page decoding into filterable material cache.** - **Uncertain** without Tensor Cores; training can be offline, but runtime decode and cache bandwidth count. - Potential 4 GB material savings; neural texture compression and virtual texturing are prior art. - Compare against BC mip streaming using identical texel/mip quality. Measure CPU/GPU decode time, loaded bytes, cache misses, resident memory, filtering artifacts and p99 stalls. Stop if equal-quality frame cost or total VRAM is worse.
- [ ] **FORGE-RSCH-095** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE (source line 160): **Exploratory** - **Static captured splat backdrop layer with streamed LOD and raster depth/collision proxies.** - **Uncertain:** sorting, overdraw and memory can overwhelm the target; engines already provide related features. - Useful for scan-heavy scenes; novelty must be in bounded integration, not “splats in an engine.” - Match visual quality to meshes/impostors, budget splat buffers and depth proxies, measure total GPU/CPU cost and VRAM. Stop when sorting/overdraw or camera excursions break target.
- [ ] **FORGE-RSCH-096** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE (source line 160): **Modern-hardware optional** - **Work Graphs specialization for irregular GPU passes.** - **Not a GTX 1650 baseline** based on the published launch support list. - Useful on supported newer cards, but limited impact on the target. - Capability-detect; compare to optimized indirect/compute path using identical work and whole-frame profiling. Stop if no measurable benefit or maintenance cost dominates.

### 05-physics

Source: [05-physics.md](../research/05-physics.md).

- [ ] **FORGE-RSCH-097** **Review / reconcile:** RANKED OPENINGS FOR BLACK-RUPTURE (BR) (source line 169): **Highest** - **Streaming-safe, low-stall CPU physics world**: layered static/dynamic broadphase, background batch creation, conservative concurrent queries, lock-free/low-contention update, island sleeping. - Jolt’s shipped HFW evidence says engine/game integration and lock contention can dominate. Novelty should be a measurable targeted design (e.g. stream/chunk-aware broadphase maintenance), not claiming “new physics”. High GTX 1650 feasibility: CPU-first. - Recreate representative streamed scene: ~20K mixed static bodies, dynamic ragdolls, background raycasts and add/remove bursts. Capture total physics p50/p95/p99 and main-thread stalls, memory and query correctness against a Jolt baseline using the same assets/tick. - Stop if the custom architecture fails correctness, misses target p99 tick budget, or is not measurably better than using/tuning Jolt. Do not attribute a 2021 Guerrilla timing directly to Black Engine.
- [ ] **FORGE-RSCH-098** **Review / reconcile:** RANKED OPENINGS FOR BLACK-RUPTURE (BR) (source line 169): **High** - **Destruction graph + deferred debris materialization**: pre-authored bonds/support graph carries structural damage; only separated major components become rigid bodies; small debris is instanced/pooled and sleeps/coalesces. - Blast proves bond-graph stress/threshold modeling is real; games ship authored fracture. Integrating stress direction with strict body/solver budgets is more novel than raw Voronoi fracture. Strong CPU feasibility. - Drop/break structures under impulses and gravity; compare bond-selected crack vs brute connectivity and authored-only. Record structural outcome, number of spawned bodies, broadphase pairs, p99 frame time, memory and network command bytes. - Stop if break location is not visibly better than simple bond thresholds or body count/p99 cannot stay bounded under repeated destruction.
- [ ] **FORGE-RSCH-099** **Review / reconcile:** RANKED OPENINGS FOR BLACK-RUPTURE (BR) (source line 169): **High** - **Small-step XPBD soft/cloth with impact-force extraction**: use compliance-corrected constraints; apply smaller steps and one/few iterations; expose multipliers/forces to breakable joints/BR bonds. - XPBD is established and adds force estimates; small-step research improves stiffness and error per comparable work. Target feasible for secondary objects on CPU SIMD; GPU optional. - Compare equal CPU/GPU frame budget: 150K-particle stress benchmark is too high as baseline; start with ~5–20K vertices/constraints and 1–8 substeps. Test collision, material stiffness, max stretch, impact-force repeatability, cloth vs rigid coupling. - Stop if target p95 exceeds chosen budget (recommend prototype target <2 ms/tick for secondary simulation), quality gain over tuned PBD is imperceptible, or coupling causes unstable fracture.
- [ ] **FORGE-RSCH-100** **Review / reconcile:** RANKED OPENINGS FOR BLACK-RUPTURE (BR) (source line 169): **Medium** - **Deterministic edit-command log, floating state correction**: make topology/fracture edits stable and reproducible; treat dynamic transforms as synced/replay under explicit deterministic contract. - Teardown production example shows why exact world edits matter while rigid state sync stays practical. Novelty depends on editor/mod/network use and deterministic event hashing, not fixed-point everywhere. - Same seeded blast/cut event on Windows x64/ARM64, repeated builds and replay; compare resulting bond graph/voxel state hashes exactly, then measure compressed event bytes and apply time vs geometry snapshots. Rigid-body state gets separately measured drift/correction. - Stop claiming cross-platform determinism if hashes diverge; if event log exceeds snapshot bandwidth/time or replay blocks gameplay, use snapshots for late joins.
- [ ] **FORGE-RSCH-101** **Review / reconcile:** RANKED OPENINGS FOR BLACK-RUPTURE (BR) (source line 169): **Medium** - **Hybrid broadphase dispatcher**: static tree/quadtree, SAP or grid for homogeneous active debris, with deterministic pair ordering before solver. - Broadphase data shows grid excels on thousands of similar objects; Jolt tree supports variable shapes/queries/streaming. Novelty is switching per workload under hard caps. CPU friendly. - Benchmark SAP, dynamic tree, uniform grid and 2-way hybrid on same target scenes: dispersed 3K–30K objects, static-heavy world, clustered debris, size disparities. Measure candidate ratio, rebuild/update, memory, p99 and no-missed-pair validation. - Stop if selection overhead or hybrid fragmentation costs outweigh a single engine broadphase; forbid global “grid always faster” policy.
- [ ] **FORGE-RSCH-102** **Review / reconcile:** RANKED OPENINGS FOR BLACK-RUPTURE (BR) (source line 169): **Low/conditional** - **GPU broadphase/XPBD tier for massive homogeneous secondary effects.** - GPU Gems demonstrates old-GPU massive broadphase/particle throughput; modern GPU rigid/cloth products exist. But GTX 1650 4 GB and transfers are the gate. - Batch 3K–30K homogeneous independent shapes or one cloth with GPU-resident data; compare CPU SIMD baseline including dispatch, copies, synchronization, readback and competition with rendering. - Stop if full-frame p95 worsens, CPU already meets tick, workload below occupancy threshold, memory/transfer dominates, or GPU collisions need readback each iteration.

### 06-characters

Source: [06-characters.md](../research/06-characters.md).

- [ ] **FORGE-RSCH-103** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE CHARACTER PIPELINE (source line 148): **Highest** - **CPU-first VTuber control bus**: MediaPipe-style single-face controls + head/eye/blink/brow/jaw mapping + timestamped TTS/audio visemes and confidence/smoothing. - Direct streaming value; small control stream, no mandatory CUDA. Distinctiveness is latency/resilience/retarget for a stylized robot, not inventing face landmarks. - 10-minute test on target laptop: 720p webcam, audio/TTS, avatar render and OBS. Measure inference p50/p95, audio-to-mouth delay, missed frames, CPU/GPU utilization, blink/jaw expression error through occlusion/lighting/mirroring. Stop if tracking destabilizes full-frame p95 or lip delay; reduce input res/rate or fallback to jaw envelope / precomputed visemes.
- [ ] **FORGE-RSCH-104** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE CHARACTER PIPELINE (source line 148): **High** - **Seven-quill hybrid secondary motion**: authored rest/pose plus velocity skinning or short XPBD chains only on seven quills; capsule contacts at head/shoulders; reset on teleport. - Strong mascot identity, tiny subsystem, feasible CPU-first. Novelty from robust seven-quill control/artist parameters and stream-ready sync. - Compare authored, velocity-skin and 2/4-segment chains during idle, quick turn, jump and teleports. Measure quality, quill/body intersections, jitter, latency, p95 CPU. Stop if it exceeds proposed <0.2 ms CPU budget or deforms signature spread; use authored/velocity-only fallback.
- [ ] **FORGE-RSCH-105** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE CHARACTER PIPELINE (source line 148): **High** - **LBS default + DQS where it visibly fixes collapse**; DQS at neck/quill roots and limited face transitions, corrective shapes at selected extremes. - 2007 evidence says DQS nearly matches LBS cost while improving twisting; low complexity/impact. - Compare LBS/DQS/corrective variants on mascot extreme poses at 4/8 influences, 1–4 instances; measure total skin+render ms, VRAM, silhouette and joint volume. Stop where DQS cost lacks visible quality gain.
- [ ] **FORGE-RSCH-106** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE CHARACTER PIPELINE (source line 148): **High/medium** - **Analytic IK before whole-body IK:** two-bone hand reach/foot placement/head aim; optional low-iteration FBIK for balance. - Simple, local and interactive; strong streaming use for talking, reaching and physical presentation. - Test unreachable targets, pole flips, hand props, uneven floor, animation blend and repeated target changes at 2-bone vs 4/8/16 FBIK iterations. Measure per-avatar CPU ms/error. Stop if solve fights base animation or costs materially more than simple IK.
- [ ] **FORGE-RSCH-107** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE CHARACTER PIPELINE (source line 148): **Medium** - **Memory-aware Motion Matching only when locomotion breadth needs it; learned compression as a measured alternate.** - Motion Matching is shipped; learned method reports substantial memory reduction. For mostly seated/talking robot, authored state graph may be better. - Same motion set/pose error compare authored graph, regular search and learned. Measure database/model memory, CPU query/inference p95, transition quality and frame impact on target. Stop if the small graph is cheaper/equally expressive or learned inference cost is unverified/unacceptable.
- [ ] **FORGE-RSCH-108** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE CHARACTER PIPELINE (source line 148): **Medium** - **Offline neural/corrective face refinement; lightweight runtime controls.** - Neural sculpting could reduce manual correctives while CPU control remains simple. - Capture varied facial poses, compare correction quality and exported blendshape/rig evaluation cost vs hand-authored correctives. Stop if the network must evaluate every vertex at runtime or retargeting is harder than authoring a small corrective set.

### 07-materials

Source: [07-materials.md](../research/07-materials.md).

- [ ] **FORGE-RSCH-109** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE (materials/transparency) (source line 60): 1 - **Unified residency brain: one streaming scheduler owning geometry clusters AND texture pages** (extends G1; hardware-VT's tile-management weakness is the opening) - Stream a scene with both cluster and tile pressure; compare against separate UE-style systems on p95/p99 + missed-page stalls - If no measurable win vs two independent systems
- [ ] **FORGE-RSCH-110** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE (materials/transparency) (source line 60): 2 - **BM-native OIT riding the vis-buffer dispatch** (moment-based, shared buffers) - Render heavy-transparency scene vs standalone WBOIT/MBOIT pass; full-frame cost - If separate-pass OIT wins
- [ ] **FORGE-RSCH-111** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE (materials/transparency) (source line 60): 3 - **Bounded-depth layer stack materials** (≤2 layers, few permutations) — scope decision enabling the "afternoon" pillar - Count permutations; shader compile time; artist expressiveness check on Lightning's materials - If artists hit the depth limit constantly
- [ ] **FORGE-RSCH-112** **Review / reconcile:** RANKED OPENINGS FOR BLACK ENGINE (materials/transparency) (source line 60): 4 - Black-native texture codec (beyond BC7) - Beat BC7 quality/bandwidth on representative textures - Almost certainly dead — fixed-function sampling is the bar; attempt only after 1–3 ship

### 08-reflections-lights-post

Source: [08-reflections-lights-post.md](../research/08-reflections-lights-post.md).

- [ ] **FORGE-RSCH-113** **Review / reconcile:** RANKED OPENINGS (reflections / lights / post) (source line 47): 1 - **Screen→SDF specular chain** (SSR → BH SDF trace → cubemap → HWRT; no disocclusion seam on potato tier) - Reflective scene: SDF-spec vs SSR+cubemap on quality metrics (seam artifacts, off-screen correctness) + full-frame ms on reference tier - If SDF specular exceeds ~1ms or quality indistinguishable
- [ ] **FORGE-RSCH-114** **Review / reconcile:** RANKED OPENINGS (reflections / lights / post) (source line 47): 2 - **RIS direct lights with SDF shadow rays** (stochastic many-lights, shadow-map-free on the SDF tier) - 50–200 dynamic lights scene vs clustered-deferred + VSM; noise/stability + p95/p99 - If SDF shadow rays too slow at 1650 or variance unmanageable
- [ ] **FORGE-RSCH-115** **Review / reconcile:** RANKED OPENINGS (reflections / lights / post) (source line 47): 3 - **Tile-classification-first SSR** (SSSR pattern adopted for BU/BH; only trace where roughness matters) - Straight port + measure; low risk - Commodity — no stop needed, just budget check
- [ ] **FORGE-RSCH-116** **Review / reconcile:** RANKED OPENINGS (reflections / lights / post) (source line 47): 4 - Deferred-vis-buffer-by-default contract (Phase 1.0 decision, no spike) - — - —

### 09-shadows-terrain

Source: [09-shadows-terrain.md](../research/09-shadows-terrain.md).

- [ ] **FORGE-RSCH-117** **Review / reconcile:** RANKED OPENINGS (source line 52): 1 - **Terrain-as-BM-clusters: one representation, three consumers** (render BM / light BH SDF / collide BR proxies; destruction via edit-command log) - Dig-cave demo; per-consumer update cost vs separate systems; p99 - If update cost exceeds 3× separate-system totals
- [ ] **FORGE-RSCH-118** **Review / reconcile:** RANKED OPENINGS (source line 52): 2 - **Analytic-quadric character SDF** (rigid robot parts get exact closed-form SDFs; blended into BH field; character shadows/AO with zero field regeneration) - Lightning silhouette: SDF shadow quality vs baked-DF; update cost on pose change - If blending artifacts visible or cost > 0.5ms
- [ ] **FORGE-RSCH-119** **Review / reconcile:** RANKED OPENINGS (source line 52): 3 - **VSM-lite page-cached tier with invalidation budgets** (0.4–0.8ms/light evidence = the budget to enforce; G1 scheduler owns pages) - Standard-tier many-light scene; enforce per-light invalidation budget - If cache misses dominate (moving-everything scenes)

### 10-audio-vfx

Source: [10-audio-vfx.md](../research/10-audio-vfx.md).

- [ ] **FORGE-RSCH-120** **Review / reconcile:** RANKED OPENINGS (source line 41): 1 - **Zero-copy audio fabric** (WASAPI ring destination, TTS streams into it, timestamped for G-CHAR-1 sync) - End-to-end TTS→speaker latency + CPU% during a stream simulation - If >100ms latency or CPU budget blown
- [ ] **FORGE-RSCH-121** **Review / reconcile:** RANKED OPENINGS (source line 41): 2 - **SDF-occluded spatial audio** (per-source SDF raycast for occlusion, HRTF binaural) - Occlusion correctness vs portals/volumes approach; CPU cost per active source - If per-source queries exceed budget at 32+ sources
- [ ] **FORGE-RSCH-122** **Review / reconcile:** RANKED OPENINGS (source line 41): 3 - **Particles as BM/BH clients** (SDF collision + probe lighting, sort-free additive tier) - 1M additive particles + SDF collisions vs standalone particle sim; full-frame p99 - If SDF queries dominate frame
- [ ] **FORGE-RSCH-123** **Review / reconcile:** RANKED OPENINGS (source line 41): 4 - Energy-archetype VFX model (fixed-function, no graph editor) - Artist test on Lightning's stream effects - If artists blocked by parameter limits

### 11-nanite-deep

Source: [11-nanite-deep.md](../research/11-nanite-deep.md).

- [ ] **FORGE-RSCH-124** **Review / reconcile:** RANKED IMPLICATIONS FOR BM (updates to Gap Map) (source line 62): **G2 (animated virtual geometry) has an experimental precedent** — Epic crossed the line in 5.5; the gap is now "production-quality," not "unshipped." Skinning-at-cluster-level remains the open design space.
- [ ] **FORGE-RSCH-125** **Review / reconcile:** RANKED IMPLICATIONS FOR BM (updates to Gap Map) (source line 62): **Displacement-as-compression (Karis) should merge with G5** — implicit/field detail and displaced base cages are the same idea; our BM spikes should treat displacement fields as a first-class BM citizen from day one (author low, amplify up — artists prefer it).
- [ ] **FORGE-RSCH-126** **Review / reconcile:** RANKED IMPLICATIONS FOR BM (updates to Gap Map) (source line 62): **METIS recipe banked** (UFactor=1, undershoot partitions, shared-vertex-weighted edges) — Spike A's cluster builder starts here, not from scratch.
- [ ] **FORGE-RSCH-127** **Review / reconcile:** RANKED IMPLICATIONS FOR BM (updates to Gap Map) (source line 62): **SW raster later, DAG first** — Bevy's burnout-informed sequencing matches our spike order (Spike A/B before D).
- [ ] **FORGE-RSCH-128** **Review / reconcile:** RANKED IMPLICATIONS FOR BM (updates to Gap Map) (source line 62): **Texture atomics + background-discard + fast clears** — free implementation lessons for Spike D.
- [ ] **FORGE-RSCH-129** **Review / reconcile:** RANKED IMPLICATIONS FOR BM (updates to Gap Map) (source line 62): **Persistent threads: console-only** — Epic removed them from PC paths; our PC-first pipeline designs multipass from the start.
- [ ] **FORGE-RSCH-130** **Review / reconcile:** RANKED IMPLICATIONS FOR BM (updates to Gap Map) (source line 62): **CLAS/Mega Geometry** — new input for G7 (one pipeline spanning triangles+RT) and the BH HWRT tier.

### 12-lumen-deep

Source: [12-lumen-deep.md](../research/12-lumen-deep.md).

- [ ] **FORGE-RSCH-131** **Review / reconcile:** 4. WHAT THIS MEANS FOR BH (design synthesis) (source line 28): **BH's target architecture is now de-risked:** the industry converged on (screen traces) + (world-space probes, occlusion-aware) + (surface/world radiance cache with temporal propagation for bounces) + (SDF for tracing). BH's differentiation must be: **SDF-traced probes (no HWRT) at 1650-class** + the shared-structure doctrine (one SDF for render/light/shadow/audio/collision).
- [ ] **FORGE-RSCH-132** **Review / reconcile:** 4. WHAT THIS MEANS FOR BH (design synthesis) (source line 28): **Bounce cost = cache latency, not rays.** BH's surface-cache update policy is a *scheduling* problem (G1's domain), not a tracing problem. Multi-bounce quality on potato tier = update-rate budgeting.
- [ ] **FORGE-RSCH-133** **Review / reconcile:** 4. WHAT THIS MEANS FOR BH (design synthesis) (source line 28): **The leak war is won with probe relocation/occlusion** (DDGI depth-moments; Epic's clipmap bias) — budget for it explicitly, it's where probe GI implementations die.
- [ ] **FORGE-RSCH-134** **Review / reconcile:** 4. WHAT THIS MEANS FOR BH (design synthesis) (source line 28): **Fallback tiers already exist in Epic's own roadmap:** Lumen Probes/Lite (5.8) for Switch-2-class — our G3 test must beat *that* on the 1650, not just "no GI."

### 13-corners

Source: [13-corners.md](../research/13-corners.md).

- [ ] **FORGE-RSCH-135** **Review / reconcile:** Black Engine Research 13 — The Corners: Lumen Graveyard (full read) + Simplification + Honest Gap Ledger (source line 1): Review the concrete proposals and acceptance criteria in this section: Black Engine Research 13 — The Corners: Lumen Graveyard (full read) + Simplification + Honest Gap Ledger
- [ ] **FORGE-RSCH-136** **Review / reconcile:** 3. HONEST GAP LEDGER — what remains unresearched (the commitment list) (source line 35): 1 - Full fetch: Lumen SIGGRAPH 2022 PDF + Richermoz hardware-VT PDF + Karis remaining tessellation posts (variable-sized work, vertex dedup, vis-buffer) - Currently indexed/partial - Before BM Spike B/D, BH Spike A
- [ ] **FORGE-RSCH-137** **Review / reconcile:** 3. HONEST GAP LEDGER — what remains unresearched (the commitment list) (source line 35): 2 - DDGI paper math (octahedral maps, depth moments, relocation) - G3's core algorithm - Before BH Spike A
- [ ] **FORGE-RSCH-138** **Review / reconcile:** 3. HONEST GAP LEDGER — what remains unresearched (the commitment list) (source line 35): 3 - Occlusion culling beyond Nanite: research lineage (two-pass HZB variants, GPU BVH culling, Hi-Z streaming — Karis's "streaming HiZ" unsolved item) - G8 - Before BM Spike C
- [ ] **FORGE-RSCH-139** **Review / reconcile:** 3. HONEST GAP LEDGER — what remains unresearched (the commitment list) (source line 35): 4 - Virtual memory page tables / GPU address space design (how Nanite maps pages; DX12 reserved resource internals) - BM Spike E - Before Spike E
- [ ] **FORGE-RSCH-140** **Review / reconcile:** 3. HONEST GAP LEDGER — what remains unresearched (the commitment list) (source line 35): 5 - Light grids / probe occlusion details beyond briefs 02/12 - G3, G-LIGHT-2 - Before BH Spike A
- [ ] **FORGE-RSCH-141** **Review / reconcile:** 3. HONEST GAP LEDGER — what remains unresearched (the commitment list) (source line 35): 6 - Shader permutation management & PSO precaching internals (FastGeo study banked; full design space not) - Few-permutations pillar - Phase 1.0
- [ ] **FORGE-RSCH-142** **Review / reconcile:** 3. HONEST GAP LEDGER — what remains unresearched (the commitment list) (source line 35): 7 - Editor/tooling UX research (the "afternoon pillar" has ZERO research: Godot's UX wins, Blender's learnability studies, onboarding funnels) - Pillar 4 - Before Year 3 tooling
- [ ] **FORGE-RSCH-143** **Review / reconcile:** 3. HONEST GAP LEDGER — what remains unresearched (the commitment list) (source line 35): 8 - Animation runtime internals beyond brief 06 (pose search data structures, GPU skinning pipelines) - G2/CHAR - Before character spikes
- [ ] **FORGE-RSCH-144** **Review / reconcile:** 3. HONEST GAP LEDGER — what remains unresearched (the commitment list) (source line 35): 9 - DirectStorage deep internals + .bsx format design space - G1 - Before Phase 1.0 asset contract
- [ ] **FORGE-RSCH-145** **Review / reconcile:** 3. HONEST GAP LEDGER — what remains unresearched (the commitment list) (source line 35): 10 - Armilary-invention feasibility pre-checks (each spec'd idea vs this research corpus) - constitution - Ongoing

### 14-lumen-deck-notes

Source: [14-lumen-deck-notes.md](../research/14-lumen-deck-notes.md).

- [ ] **FORGE-RSCH-146** **Review / reconcile:** 4. BH DESIGN NOTES (what we adopt / where we differ) (source line 51): Adopt: two-level probe resolutions as starting constants (screen 1/16+8×8, world 1/256 + 32×2[unresolved original notation]32 (not a verified design constant)), plane-aware interpolation, probe-space filtering, priority-queue fixed-cost updates, lost-energy-not-leak asymmetry (graveyard post)
- [ ] **FORGE-RSCH-147** **Review / reconcile:** 4. BH DESIGN NOTES (what we adopt / where we differ) (source line 51): Differ (our G3): world probes traced against **our own SDF without HWRT**; card generation from **BM clusters directly** (we already have clustered geometry with bounds — Lumen re-derives surfels from triangles; our clusters ARE surfel-like already — a real cost advantage: skip Lumen's 64-ray voxelization step)
- [ ] **FORGE-RSCH-148** **Review / reconcile:** 4. BH DESIGN NOTES (what we adopt / where we differ) (source line 51): The virtual-surface-cache feedback loop is structurally identical to BM's cluster streaming — reinforces G-MAT-1 (one feedback/residency system for both)

### 15-ddgi-culling

Source: [15-ddgi-culling.md](../research/15-ddgi-culling.md).

- [ ] **FORGE-RSCH-149** **Review / reconcile:** Reconcile remaining research proposals, gates and evidence in 15-ddgi-culling.md against existing Forge IDs and current implementation; extract only actionable unresolved work.

### 16-gigavoxels-dp

Source: [16-gigavoxels-dp.md](../research/16-gigavoxels-dp.md).

- [ ] **FORGE-RSCH-150** **Review / reconcile:** What Black Engine should take away (source line 62): Measure per-core work occupancy and frame-tail starvation, not only average GPU utilization. Their timeline tool exposed the actual problem clearly.
- [ ] **FORGE-RSCH-151** **Review / reconcile:** What Black Engine should take away (source line 62): A single residency entry needs explicit states (missing / requested / producing / resident / empty); CAS deduplicates requests.
- [ ] **FORGE-RSCH-152** **Review / reconcile:** What Black Engine should take away (source line 62): Separate producer/consumer work can overlap; demand bursts and the frame tail are the target, not mean throughput alone.
- [ ] **FORGE-RSCH-153** **Review / reconcile:** What Black Engine should take away (source line 62): Use the paper as a *counterexample to careless adoption*: CUDA CDP has large memory overhead, a rare correctness race, and is not portable to our D3D12 baseline. Reimplementing the exact scheme in D3D12/Work Graphs is not proven possible or useful.
- [ ] **FORGE-RSCH-154** **Review / reconcile:** What Black Engine should take away (source line 62): Its voxel cache assumption is not our whole engine. For BM/texture streaming, the page scheduler must retain resource budgets, cancellation/priority, and strict visible-page completeness; missing pixels are a correctness failure, not an acceptable trade.

### 17-advances-archive-catalog

Source: [17-advances-archive-catalog.md](../research/17-advances-archive-catalog.md).

- [ ] **FORGE-RSCH-155** **Review / reconcile:** 4. Next extraction sequence (do not bulk download) (source line 65): **Download small PDF-with-notes first:** PSSR 2026; VRRT 2026; NanoMesh 2024; GIBS2 2024; Neural Light Grid 2024; HypeHype lighting 2025; idTech8 GI 2025; AVBOIT 2025; Assassin’s Creed Shadows RT 2025.
- [ ] **FORGE-RSCH-156** **Review / reconcile:** 4. Next extraction sequence (do not bulk download) (source line 65): Parse speaker notes/PDF text, store technical results with exact page, test hardware, resolution, settings, cost scope, and caveats.
- [ ] **FORGE-RSCH-157** **Review / reconcile:** 4. Next extraction sequence (do not bulk download) (source line 65): Before larger downloads ask Director only if a file is blocked/too large or needs human access.
- [ ] **FORGE-RSCH-158** **Review / reconcile:** 4. Next extraction sequence (do not bulk download) (source line 65): Later, inspect early years (2006–2012) carefully: older indexes often provide course notes as combined PDFs, plus AVI/PPT resources; title extraction is less regular. Extract only foundational topics not already covered by modern research.
- [ ] **FORGE-RSCH-159** **Review / reconcile:** 4. Next extraction sequence (do not bulk download) (source line 65): Update Gap Map only for findings that materially alter an opening or its feasibility; don't turn archive coverage into a feature wish-list.

### 18-pssr-deep

Source: [18-pssr-deep.md](../research/18-pssr-deep.md).

- [ ] **FORGE-RSCH-160** **Review / reconcile:** Black-Upscale: hypotheses to test later, not design commitments (source line 70): **First-party non-ML baseline first:** establish a reproducible temporal reconstruction baseline with documented motion, jitter, history and reset conventions. Sony's results do not prove AI is required, nor that conventional math alone matches PSSR.
- [ ] **FORGE-RSCH-161** **Review / reconcile:** Black-Upscale: hypotheses to test later, not design commitments (source line 70): **Split responsibilities:** compare an explicit filter and blend with a small decision mechanism; first test hand-authored decisions, then investigate a first-party trained model only if training data, inference implementation, licensing and costs are feasible under Article Zero. Studying the presentation does not authorize copying proprietary code, weights, or assets; evaluate patent and other legal restrictions separately.
- [ ] **FORGE-RSCH-162** **Review / reconcile:** Black-Upscale: hypotheses to test later, not design commitments (source line 70): **Scale-aware filter footprint:** compare output-space and input-space sampling on matched scenes and costs at 1×, 1.5×, 2× and 3× linear scales. Test whether direction-aware filters improve thin edges without excess blur or ringing.
- [ ] **FORGE-RSCH-163** **Review / reconcile:** Black-Upscale: hypotheses to test later, not design commitments (source line 70): **Temporal failure cases:** use slow-changing indirect lighting, bright neon, foliage, thin wires, disocclusion, fast motion, camera cuts, transparent particles, exposure changes, and dynamic resolution changes. Record ghosting, shimmer, stability and fine-detail loss separately.
- [ ] **FORGE-RSCH-164** **Review / reconcile:** Black-Upscale: hypotheses to test later, not design commitments (source line 70): **Measure the whole system:** identify exact GPU/CPU/driver, input/output dimensions, scene and camera path; compare full frame and pass timings, p50/p95/p99, resident/peak VRAM, transient memory, power where measurable, and visual quality. Include preprocessing and any inference overhead, not just the network kernel. Use the reference low-end tier before drawing conclusions.
- [ ] **FORGE-RSCH-165** **Review / reconcile:** Black-Upscale: hypotheses to test later, not design commitments (source line 70): **Training feasibility is separate:** a first-party neural approach would require lawful datasets, reference images, training compute, own inference implementation and explicit model/version provenance. Sony's GPU-week claim cannot be treated as our budget.

### 19-competitor-cheat-codes-unity-godot-unreal

Source: [19-competitor-cheat-codes-unity-godot-unreal.md](../research/19-competitor-cheat-codes-unity-godot-unreal.md).

- [ ] **FORGE-RSCH-166** **Review / reconcile:** 4. Cross-engine synthesis — what Black Engine should adopt (source line 134): Adaptive hierarchy work - Nanite - Compare level-synchronous, compacted frontier and adaptive fanout on identical scenes - P0
- [ ] **FORGE-RSCH-167** **Review / reconcile:** 4. Cross-engine synthesis — what Black Engine should adopt (source line 134): GPU visible compaction - Nanite / Unity GPU Resident Drawer - Add append/compaction + count/indirect contract after RHI capability and overflow behavior are designed - P0
- [ ] **FORGE-RSCH-168** **Review / reconcile:** 4. Cross-engine synthesis — what Black Engine should adopt (source line 134): Conservative temporal HZB - Unity GPU occlusion + Nanite culling - Build depth pyramid, temporal validity rules, conservative fallback and oracle tests - P0
- [ ] **FORGE-RSCH-169** **Review / reconcile:** 4. Cross-engine synthesis — what Black Engine should adopt (source line 134): Typed buffer render graph - Unreal RDG + Unity RenderGraph - Extend FrameGraph to buffers, access hazards, lifetimes, aliasing and diagnostics - P0
- [ ] **FORGE-RSCH-170** **Review / reconcile:** 4. Cross-engine synthesis — what Black Engine should adopt (source line 134): Spatially partitioned instancing - Godot MultiMesh + Unity BRG - Batch by mesh/material/cell; preserve fine culling - P1
- [ ] **FORGE-RSCH-171** **Review / reconcile:** 4. Cross-engine synthesis — what Black Engine should adopt (source line 134): Streaming budgets and hysteresis - Nanite pools + World Partition - Budgeted pages, priority, in-flight caps, high/low watermarks, fallback representation - P1
- [ ] **FORGE-RSCH-172** **Review / reconcile:** 4. Cross-engine synthesis — what Black Engine should adopt (source line 134): Data-oriented CPU execution - Unity ECS/Burst/Jobs - Extend SoA; use explicit job dependencies and range-safe parallel loops where measured - P1
- [ ] **FORGE-RSCH-173** **Review / reconcile:** 4. Cross-engine synthesis — what Black Engine should adopt (source line 134): Renderer capability tiers - Godot - Define low-cost/core/advanced profiles from actual capability checks - P1
- [ ] **FORGE-RSCH-174** **Review / reconcile:** 4. Cross-engine synthesis — what Black Engine should adopt (source line 134): Background asset pipeline - Godot loader + Unreal Tasks - DAG-based read/decode/build/upload with cancellation and backpressure - P1
- [ ] **FORGE-RSCH-175** **Review / reconcile:** 4. Cross-engine synthesis — what Black Engine should adopt (source line 134): Diagnostics/visualizers - Nanite/RDG + Unity Debugger - Expose frontier size, cull reasons, HZB validity, page pressure, graph lifetimes and per-pass timing - P0

### 20-black-mesh-continuous-lod

Source: [20-black-mesh-continuous-lod.md](../research/20-black-mesh-continuous-lod.md).

- [ ] **FORGE-RSCH-176** **Review / reconcile:** Next engineering gates (source line 84): Profile and optimize recursive spatial hierarchy build time. The 7,938-triangle terrain fixture currently takes 24.444 s to build and 46 ms to validate; see docs/NEXT.md.
- [ ] **FORGE-RSCH-177** **Review / reconcile:** Next engineering gates (source line 84): Add adversarial GPU traversal tests for empty/deep/all-coarse/all-fine/mixed-depth frontiers, counter overflow, selected-cluster capacity, synchronization, transforms and multi-view policy.
- [ ] **FORGE-RSCH-178** **Review / reconcile:** Next engineering gates (source line 84): Add shared atlas caching, memory accounting, device-loss recovery and fence-safe retirement.
- [ ] **FORGE-RSCH-179** **Review / reconcile:** Next engineering gates (source line 84): Extend seam and attribute support to curved/non-planar/multi-patch boundaries and production vertex/material data.
- [ ] **FORGE-RSCH-180** **Review / reconcile:** Next engineering gates (source line 84): Build the production import/payload, HZB, visibility/material and streaming systems.
- [ ] **FORGE-RSCH-181** **Review / reconcile:** Next engineering gates (source line 84): Meet the vision's ≥10M-triangle no-manual-LOD demo gate.
- [ ] **FORGE-RSCH-182** **Review / reconcile:** Next engineering gates (source line 84): Compare fairly with Unreal Nanite and claim advantages only when repeatable quality/performance/memory evidence supports them.

### 21-black-horizon-v1-lighting-foundations

Source: [21-black-horizon-v1-lighting-foundations.md](../research/21-black-horizon-v1-lighting-foundations.md).

- [ ] **FORGE-RSCH-183** **Review / reconcile:** Reconcile remaining research proposals, gates and evidence in 21-black-horizon-v1-lighting-foundations.md against existing Forge IDs and current implementation; extract only actionable unresolved work.

### 22-project-horizon-empirical-findings

Source: [22-project-horizon-empirical-findings.md](../research/22-project-horizon-empirical-findings.md).

- [ ] **FORGE-RSCH-184** **Review / reconcile:** Research backlog (source line 21): Native cluster-order source representation with conservative visibility, followed by resident GPU PBR streams and parent/material validation.
- [ ] **FORGE-RSCH-185** **Review / reconcile:** Research backlog (source line 21): GPU timestamps and CPU submission overhead with stable driver; report warmed/cold separately, matched scene and settings, readback-free timing, memory and frame percentiles.
- [ ] **FORGE-RSCH-186** **Review / reconcile:** Research backlog (source line 21): HDR equivalence, page-boundary and dynamic caster/camera/Sun tests; no inference from displayed LDR alone.
- [ ] **FORGE-RSCH-187** **Review / reconcile:** Research backlog (source line 21): Natural cloud composition, actual atmosphere-derived lighting, vegetation transmission, water and reflection probes. Compare physical reference and retain quality gates.

### 23-rendering-frontiers-2026-12-01

Source: [23-rendering-frontiers-2026-12-01.md](../research/23-rendering-frontiers-2026-12-01.md).

- [ ] **FORGE-RSCH-188** **Review / reconcile:** 5. Experimental queue and rejection policy (source line 58): Review the concrete proposals and acceptance criteria in this section: 5. Experimental queue and rejection policy

### 24-black-cinema-animation-2d-2026-12-01

Source: [24-black-cinema-animation-2d-2026-12-01.md](../research/24-black-cinema-animation-2d-2026-12-01.md).

- [ ] **FORGE-RSCH-189** **Review / reconcile:** 5. Acceptance and roadmap sequencing (source line 39): Review the concrete proposals and acceptance criteria in this section: 5. Acceptance and roadmap sequencing

### 25-procedural-modeling-ai-2026-12-01

Source: [25-procedural-modeling-ai-2026-12-01.md](../research/25-procedural-modeling-ai-2026-12-01.md).

- [ ] **FORGE-RSCH-190** **Review / reconcile:** Delivery sequence (source line 39): Review the concrete proposals and acceptance criteria in this section: Delivery sequence

### 26-platform-production-research-2026-12-01

Source: [26-platform-production-research-2026-12-01.md](../research/26-platform-production-research-2026-12-01.md).

- [ ] **FORGE-RSCH-191** **Review / reconcile:** Benchmark specification draft (DEMO-16/17/19) (source line 22): Review the concrete proposals and acceptance criteria in this section: Benchmark specification draft (DEMO-16/17/19)

### 27-acceptance-and-documentation-design-2026-12-01

Source: [27-acceptance-and-documentation-design-2026-12-01.md](../research/27-acceptance-and-documentation-design-2026-12-01.md).

- [ ] **FORGE-RSCH-192** **Review / reconcile:** Acceptance fixtures and documentation design (source line 1): ENV-2 - Extract placed asset triangles, enumerate AABB overlaps with a spatial index, distinguish intended support/contact from penetration, and perform exact narrow-phase checks including containment. Validate against artificial intersecting/contained/disjoint pairs. Walk all navigation routes with swept clearance. Report every unresolved intersection, asset IDs, coordinates and close-up captures. The v31 12-camera test is not a full collision audit.
- [ ] **FORGE-RSCH-193** **Review / reconcile:** Acceptance fixtures and documentation design (source line 1): BU-13 - Capture matched 1080p native and reconstructed outputs over a fixed dolly, pan, cut, moving character, fine foliage and disocclusion route. Record internal resolution, motion vectors, history masks, camera jitter, p50/p95 GPU time and per-frame error versus a supersampled reference. Include temporal error and inspected videos; no invented single quality score.
- [ ] **FORGE-RSCH-194** **Review / reconcile:** Acceptance fixtures and documentation design (source line 1): PERF-10 - Run the same scene and feature settings at 720p, 1080p, 1440p and 2160p, with readback disabled for timings and separate capture passes. Record adapter, driver, temperatures, warmup, sample count and allocation failures. Do not extrapolate a 720p measurement as native 1080p.
- [ ] **FORGE-RSCH-195** **Review / reconcile:** Acceptance fixtures and documentation design (source line 1): DATA-1 - Canonical internal distances in meters, angles in radians, linear color for lighting, versioned external coordinate conversion and explicit texture color space. Existing row-vector matrix conventions control; verify handedness, front face and UV orientation at import/export boundaries. Stable IDs independent of display names, namespaced asset keys, collision detection for duplicate identifiers. Test mirrored and scaled imports.
- [ ] **FORGE-RSCH-196** **Review / reconcile:** Acceptance fixtures and documentation design (source line 1): PORT-7 - Apple hardware evaluation: inspect native Metal feature support and Vulkan portability lifecycle, compare a clear/draw, depth sampling, descriptor-equivalent binding and shader translation smoke fixture. Check native SDK, signing and deployment rules. See official Apple games guide and MoltenVK. No tested Mac path yet.
- [ ] **FORGE-RSCH-197** **Review / reconcile:** Acceptance fixtures and documentation design (source line 1): OPS-16 - Contributor draft: one scoped change per review, describe problem, preserve reference, supply build/test logs, include screenshots for visible changes, report failed tests, document limitations and dependencies, do not claim unmeasured speedups. Review must explicitly approve destructive actions or release publication. Add CI enforcement later.
- [ ] **FORGE-RSCH-198** **Review / reconcile:** Acceptance fixtures and documentation design (source line 1): DEMO-5 - Foliage fixture: fixed seed, 1k/10k instances, thin alpha-tested leaves at subpixel scale, camera sweep, shadow edges and moving wind when available. Compare coverage against full-resolution reference, memory, draw submissions, CPU/GPU timings and temporal stability.
- [ ] **FORGE-RSCH-199** **Review / reconcile:** Acceptance fixtures and documentation design (source line 1): DEMO-6 - Dense-cloud fixture: fixed weather seed, camera path from under cloud base through dense layer to above clouds, with camera cuts and changing sunlight. Record density/lighting settings and cache hits versus misses; compare full optical reference, per-frame error, temperatures and p95. No stationary-cache-only headline.
- [ ] **FORGE-RSCH-200** **Review / reconcile:** Acceptance fixtures and documentation design (source line 1): DEMO-7 - Exposure fixture: calibrated dark interior and bright exterior, fixed luminance swatches, prescribed camera path and exposure controls. Measure clipping, adaptation overshoot and time to settle; test history invalidation at cuts and record HDR before tone mapping.
- [ ] **FORGE-RSCH-201** **Review / reconcile:** Acceptance fixtures and documentation design (source line 1): DEMO-10 - Defect severity draft: S0 crashes/data loss/invalid resource states; S1 visible geometry clipping, missing surfaces, severe leaks, invalid color or unacceptable motion; S2 localized material/lighting defects; S3 cosmetic polish. S0/S1 block release for affected supported configuration. Report region, reproducible scene/camera, reference and known scope. Thresholds must be set before experiments and calibrated by human inspection.
- [ ] **FORGE-RSCH-202** **Review / reconcile:** Acceptance fixtures and documentation design (source line 1): AIM-21 - Structured audit event: event ID, action kind, approved scope, scene revision before/after, operation hash, result status, resource counts, undo token and redacted error category. Do not log prompts, credentials, raw reference media or arbitrary environment variables by default. Test secret canaries, denial, conflict and rollback. Define retention and opt-in diagnostics before production.
- [ ] **FORGE-RSCH-203** **Review / reconcile:** Acceptance fixtures and documentation design (source line 1): A2-28 - 2D fixture: fixed-tick animated character with parent joints, visible keyframe changes, alpha overlap, sprite frame changes, subtitle, audio marker and camera cut. Check frame hashes at repeat seek, trimmed pivot, blend weights, transparent PNG alpha and exact audio sample mapping. Compare an independently drawn reference on designated frames.

### 28-radiance-transport-deep-dive-2026-12-01

Source: [28-radiance-transport-deep-dive-2026-12-01.md](../research/28-radiance-transport-deep-dive-2026-12-01.md).

- [ ] **FORGE-RSCH-204** **Review / reconcile:** 5. Advancement gates (source line 53): Review the concrete proposals and acceptance criteria in this section: 5. Advancement gates

### 29-2d-vector-rendering-and-sprite-pipeline-2026-12-01

Source: [29-2d-vector-rendering-and-sprite-pipeline-2026-12-01.md](../research/29-2d-vector-rendering-and-sprite-pipeline-2026-12-01.md).

- [ ] **FORGE-RSCH-205** **Review / reconcile:** 2. Native implementation order (source line 26): Review the concrete proposals and acceptance criteria in this section: 2. Native implementation order
- [ ] **FORGE-RSCH-206** **Review / reconcile:** 5. Experiment matrix (source line 45): 1k/10k/100k quads: opaque, translucent, scattered, overlapping, offscreen and atlas changes.
- [ ] **FORGE-RSCH-207** **Review / reconcile:** 5. Experiment matrix (source line 45): Tiny pixel art: odd viewport dimensions, integer scale, camera subpixel position, clipping, mip behavior.
- [ ] **FORGE-RSCH-208** **Review / reconcile:** 5. Experiment matrix (source line 45): Vector: nested holes, self intersections, thin curves, degeneracy, long strokes and huge bounds; compare CPU oracle.
- [ ] **FORGE-RSCH-209** **Review / reconcile:** 5. Experiment matrix (source line 45): Motion graphics: moving mask, nested alpha, text and camera cut; compare frame hashes after repeated seek and export.
- [ ] **FORGE-RSCH-210** **Review / reconcile:** 5. Experiment matrix (source line 45): Tilemap: negative coordinates, chunk seam, incremental edits and collision update; independently verify old and new chunks.

### 30-creative-animation-and-generative-models-2026-12-01

Source: [30-creative-animation-and-generative-models-2026-12-01.md](../research/30-creative-animation-and-generative-models-2026-12-01.md).

- [ ] **FORGE-RSCH-211** **Review / reconcile:** 4. AI agent workflow acceptance (source line 31): Review the concrete proposals and acceptance criteria in this section: 4. AI agent workflow acceptance

### 31-nanite-deep-research-2026-12-27

Source: [31-nanite-deep-research-2026-12-27.md](../research/31-nanite-deep-research-2026-12-27.md).

- [ ] **FORGE-RSCH-212** **Review / reconcile:** Reconcile remaining research proposals, gates and evidence in 31-nanite-deep-research-2026-12-27.md against existing Forge IDs and current implementation; extract only actionable unresolved work.

### 32-nanite-virtualized-geometry-original-research-2026-12-27

Source: [32-nanite-virtualized-geometry-original-research-2026-12-27.md](../research/32-nanite-virtualized-geometry-original-research-2026-12-27.md).

- [ ] **FORGE-RSCH-213** **Review / reconcile:** Recommended Black Engine architecture (source line 79): Review the concrete proposals and acceptance criteria in this section: Recommended Black Engine architecture
- [ ] **FORGE-RSCH-214** **Review / reconcile:** Staged implementation and benchmark plan (source line 97): Review the concrete proposals and acceptance criteria in this section: Staged implementation and benchmark plan

### 33-next-generation-renderer-original-research-2026-12-27

Source: [33-next-generation-renderer-original-research-2026-12-27.md](../research/33-next-generation-renderer-original-research-2026-12-27.md).

- [ ] **FORGE-RSCH-215** **Review / reconcile:** Black Engine opportunity map (source line 175): **P0** - GPU capability layer + backend-neutral render graph - Production-ready - Foundation for every newer technique - Requires architectural discipline
- [ ] **FORGE-RSCH-216** **Review / reconcile:** Black Engine opportunity map (source line 175): **P0** - Stable motion vectors, jitter, history and reconstruction inputs - Production-ready - Enables TAA, upscalers, denoisers, FG - Incorrect vectors cause widespread artifacts
- [ ] **FORGE-RSCH-217** **Review / reconcile:** Black Engine opportunity map (source line 175): **P0** - GPU markers, capture hooks, benchmark scenes - Production-ready - Makes every optimization measurable - Easy to postpone
- [ ] **FORGE-RSCH-218** **Review / reconcile:** Black Engine opportunity map (source line 175): **P1** - Meshlet/cluster geometry pipeline - Production-ready - Culling, mesh shaders, RT clusters, LOD - Asset compiler complexity
- [ ] **FORGE-RSCH-219** **Review / reconcile:** Black Engine opportunity map (source line 175): **P1** - Slang evaluation / shader modularization - Production-ready with integration risk - Cross-platform shaders + future neural features - Compiler churn/versioning
- [ ] **FORGE-RSCH-220** **Review / reconcile:** Black Engine opportunity map (source line 175): **P1** - Reference path tracer - Production-ready as developer tool - Ground truth for materials/GI/denoisers - Development cost
- [ ] **FORGE-RSCH-221** **Review / reconcile:** Black Engine opportunity map (source line 175): **P1** - Hybrid ray-query lighting/reflections/shadows - Production-ready - Large visual gain without full PT - Hardware fragmentation
- [ ] **FORGE-RSCH-222** **Review / reconcile:** Black Engine opportunity map (source line 175): **P1** - Vendor-neutral reconstruction interface - Production-ready - DLSS/FSR/XeSS/MetalFX flexibility - SDK integration maintenance
- [ ] **FORGE-RSCH-223** **Review / reconcile:** Black Engine opportunity map (source line 175): **P2** - OpenUSD + MaterialX import pipeline - Production-ready - DCC interoperability - Runtime USD complexity if not isolated
- [ ] **FORGE-RSCH-224** **Review / reconcile:** Black Engine opportunity map (source line 175): **P2** - GPU-driven scene/AS construction - Emerging/production depending API - Better scaling to huge scenes - Backend differences
- [ ] **FORGE-RSCH-225** **Review / reconcile:** Black Engine opportunity map (source line 175): **P2** - SHaRC-style radiance cache - Production-capable - Strong real-time GI/path-tracing leverage - Bias, history lag
- [ ] **FORGE-RSCH-226** **Review / reconcile:** Black Engine opportunity map (source line 175): **P2** - Neural shader execution abstraction - Emerging - Future NRC/material/texture workloads - Hardware support varies
- [ ] **FORGE-RSCH-227** **Review / reconcile:** Black Engine opportunity map (source line 175): **P3** - DXR clustered geometry/PTLAS - Preview - Large dynamic RT scenes - Preview APIs/drivers
- [ ] **FORGE-RSCH-228** **Review / reconcile:** Black Engine opportunity map (source line 175): **P3** - Neural radiance caching - Experimental/early production - Compact learned GI - Vendor specialization
- [ ] **FORGE-RSCH-229** **Review / reconcile:** Black Engine opportunity map (source line 175): **P3** - Neural texture/material decoding - Emerging - Memory/material complexity reduction - Training/tool pipeline
- [ ] **FORGE-RSCH-230** **Review / reconcile:** Black Engine opportunity map (source line 175): **Research** - Neural light-transport assets / learned GI embeddings - Experimental - Potential major transport savings - Generalization and tooling
- [ ] **FORGE-RSCH-231** **Review / reconcile:** Black Engine opportunity map (source line 175): **Research** - 3D Gaussian-splat scene representation - Experimental for general engines - Strong captured-scene visualization - Editing, relighting, animation and memory constraints

### BLACK_MESH_FINDINGS

Source: [BLACK_MESH_FINDINGS.md](../research/BLACK_MESH_FINDINGS.md).

- [ ] **FORGE-RSCH-232** **Review / reconcile:** 10. Current engineering conclusion and next gates (source line 153): Review the concrete proposals and acceptance criteria in this section: 10. Current engineering conclusion and next gates

### BLACK_MESH_VISION

Source: [BLACK_MESH_VISION.md](../research/BLACK_MESH_VISION.md).

- [ ] **FORGE-RSCH-233** **Review / reconcile:** 4. Architecture roadmap (source line 72): A — Offline geometry foundation - Import, deterministic clustering, hierarchy/DAG, conservative bounds, geometric error, CPU reference - Reproducible asset outputs; structural and error invariants; CPU oracle
- [ ] **FORGE-RSCH-234** **Review / reconcile:** 4. Architecture roadmap (source line 72): B — GPU-driven visibility foundation - Native compute/storage, top-down traversal, branch rejection, visible compaction, indirect-count submission - Exact CPU/GPU oracle agreement; work counters prove no repeated ancestor traversal; D3D12 and Vulkan hardware verification
- [ ] **FORGE-RSCH-235** **Review / reconcile:** 4. Architecture roadmap (source line 72): C — Virtualized raster pipeline - Visibility buffer, cluster/triangle rasterization, deferred material resolve, multi-material/multi-mesh support - End-to-end production renderer path with image-quality and correctness comparisons
- [ ] **FORGE-RSCH-236** **Review / reconcile:** 4. Architecture roadmap (source line 72): D — Occlusion and continuous detail - HZB occlusion, simplification, continuous LOD, subpixel stability, temporal safety - No missing geometry or unacceptable popping; GPU-time and image-quality evidence
- [ ] **FORGE-RSCH-237** **Review / reconcile:** 4. Architecture roadmap (source line 72): E — Virtual memory and streaming - Page/cluster residency, async loading/uploads, eviction, feedback, memory-budget control - Sustained large-scene streaming under constrained VRAM without unsafe stalls or visual holes
- [ ] **FORGE-RSCH-238** **Review / reconcile:** 4. Architecture roadmap (source line 72): F — Production integration and scale - FrameGraph buffers, queue scheduling, asset tools, diagnostics, visualizers, broad backend/device coverage - Integrated default geometry path; repeatable large-scene benchmarks and production-quality failure handling
- [ ] **FORGE-RSCH-239** **Review / reconcile:** 5. Black-Mesh completion gates (source line 87): representative static and deforming/updated geometry cases, with supported-scope limits explicit;
- [ ] **FORGE-RSCH-240** **Review / reconcile:** 5. Black-Mesh completion gates (source line 87): end-to-end asset ingestion → cluster hierarchy → GPU visibility → raster/material resolve → final pixels;
- [ ] **FORGE-RSCH-241** **Review / reconcile:** 5. Black-Mesh completion gates (source line 87): automatic LOD and robust occlusion without missing geometry or distracting popping;
- [ ] **FORGE-RSCH-242** **Review / reconcile:** 5. Black-Mesh completion gates (source line 87): virtualized streaming and residency under a constrained VRAM budget;
- [ ] **FORGE-RSCH-243** **Review / reconcile:** 5. Black-Mesh completion gates (source line 87): D3D12 and Vulkan reference-hardware verification, plus the published backend support matrix;
- [ ] **FORGE-RSCH-244** **Review / reconcile:** 5. Black-Mesh completion gates (source line 87): CPU/GPU timings, memory residency/peak usage, streaming throughput/stalls, image quality, and scalability reports;
- [ ] **FORGE-RSCH-245** **Review / reconcile:** 5. Black-Mesh completion gates (source line 87): stress, recovery, device/resource lifetime, and long-running stability tests;
- [ ] **FORGE-RSCH-246** **Review / reconcile:** 5. Black-Mesh completion gates (source line 87): useful authoring/debug visualization and reproducible benchmark scenes.

### RESEARCH_COVERAGE_2026-12-01

Source: [RESEARCH_COVERAGE_2026-12-01.md](../research/RESEARCH_COVERAGE_2026-12-01.md).

- [ ] **FORGE-RSCH-247** **Review / reconcile:** Reconcile remaining research proposals, gates and evidence in RESEARCH_COVERAGE_2026-12-01.md against existing Forge IDs and current implementation; extract only actionable unresolved work.

### black-mesh-rhi-compute-contract-proposal

Source: [black-mesh-rhi-compute-contract-proposal.md](../research/black-mesh-rhi-compute-contract-proposal.md).

- [ ] **FORGE-RSCH-248** **Review / reconcile:** 6. Backend implementation order (source line 141): Contract review and explicit approval of public API growth.
- [ ] **FORGE-RSCH-249** **Review / reconcile:** 6. Backend implementation order (source line 141): CPU contract tests and default unsupported implementations on every backend.
- [ ] **FORGE-RSCH-250** **Review / reconcile:** 6. Backend implementation order (source line 141): D3D12 compute pipeline, descriptor binding, dispatch, buffer transitions, and indirect draw/count.
- [ ] **FORGE-RSCH-251** **Review / reconcile:** 6. Backend implementation order (source line 141): Vulkan compute pipeline, descriptor sets, dispatch, buffer barriers, and indirect draw/count.
- [ ] **FORGE-RSCH-252** **Review / reconcile:** 6. Backend implementation order (source line 141): Native tests for invalid descriptors/ranges/states, in-flight lifetime, GPU/CPU oracle equality, output overflow, and real indirect execution.
- [ ] **FORGE-RSCH-253** **Review / reconcile:** 6. Backend implementation order (source line 141): Frame-graph buffer resource compiler/executor tests, then renderer integration.
- [ ] **FORGE-RSCH-254** **Review / reconcile:** 6. Backend implementation order (source line 141): Revisit D3D11, GL 4.3+, and WebGPU only as separate backend deliverables; do not raise a capability claim until the complete usable path is implemented and verified.
- [ ] **FORGE-RSCH-255** **Review / reconcile:** 7. Open decisions for the Contract Owner (source line 151): Approve or reject the public RHI surface growth in §3.
- [ ] **FORGE-RSCH-256** **Review / reconcile:** 7. Open decisions for the Contract Owner (source line 151): Approve the initial storage-buffer-only binding layout, or require a general descriptor-set abstraction now.
- [ ] **FORGE-RSCH-257** **Review / reconcile:** 7. Open decisions for the Contract Owner (source line 151): Approve whole-buffer state tracking and no buffer aliasing for the first frame-graph revision.
- [ ] **FORGE-RSCH-258** **Review / reconcile:** 7. Open decisions for the Contract Owner (source line 151): Decide whether indexed-indirect count is required in the first GPU slice or may follow ordinary indexed-indirect after a fixed-count correctness pass.
- [ ] **FORGE-RSCH-259** **Review / reconcile:** 7. Open decisions for the Contract Owner (source line 151): Confirm that D3D12/Vulkan are the only first-wave implementations, with every other backend refusing honestly.

### black-mesh-spike-a-cluster-builder

Source: [black-mesh-spike-a-cluster-builder.md](../research/black-mesh-spike-a-cluster-builder.md).

- [ ] **FORGE-RSCH-260** **Review / reconcile:** Next questions (source line 48): Spike B: how much does a bottom-up cluster DAG increase metadata/bytes, and what conservative error bound can be maintained for merges?
- [ ] **FORGE-RSCH-261** **Review / reconcile:** Next questions (source line 48): Spike C: GPU culling and indirect draw cost, including cluster-size sensitivity and worst-case overhead.
- [ ] **FORGE-RSCH-262** **Review / reconcile:** Next questions (source line 48): Before integration: define stable on-disk cluster/meshlet metadata in .bsx v2, keeping v1 compatibility explicit.

### black-mesh-spike-b-cluster-hierarchy

Source: [black-mesh-spike-b-cluster-hierarchy.md](../research/black-mesh-spike-b-cluster-hierarchy.md).

- [ ] **FORGE-RSCH-263** **Review / reconcile:** Reconcile remaining research proposals, gates and evidence in black-mesh-spike-b-cluster-hierarchy.md against existing Forge IDs and current implementation; extract only actionable unresolved work.

### black-mesh-spike-c-culling

Source: [black-mesh-spike-c-culling.md](../research/black-mesh-spike-c-culling.md).

- [ ] **FORGE-RSCH-264** **Review / reconcile:** Remaining gates (source line 75): Work-efficient top-down GPU frontier traversal instead of repeated per-leaf ancestor walks.
- [ ] **FORGE-RSCH-265** **Review / reconcile:** Remaining gates (source line 75): Visible-ID compaction/append and capability-gated indirect count-buffer execution.
- [ ] **FORGE-RSCH-266** **Review / reconcile:** Remaining gates (source line 75): Frame Graph buffer resources, read/write hazards, transitions, and lifetime planning.
- [ ] **FORGE-RSCH-267** **Review / reconcile:** Remaining gates (source line 75): Depth-pyramid/HZB occlusion with conservative temporal validity.
- [ ] **FORGE-RSCH-268** **Review / reconcile:** Remaining gates (source line 75): Multi-material/multi-mesh draw metadata and per-cluster transform/material support.
- [ ] **FORGE-RSCH-269** **Review / reconcile:** Remaining gates (source line 75): Direct/no-culling baseline and broader spatial/visibility workloads; actual allocation/VRAM measurements; longer in-flight resource lifetime/teardown stress. CPU reference, GPU compute, indirect-draw, CPU recording, and whole-command-list timings are now measured for the first grid fixture.

### black-mesh-spike-d-gpu-driven-culling

Source: [black-mesh-spike-d-gpu-driven-culling.md](../research/black-mesh-spike-d-gpu-driven-culling.md).

- [ ] **FORGE-RSCH-270** **Review / reconcile:** Reconcile remaining research proposals, gates and evidence in black-mesh-spike-d-gpu-driven-culling.md against existing Forge IDs and current implementation; extract only actionable unresolved work.

### physics-rigid-body-roadmap-2026-12-17

Source: [physics-rigid-body-roadmap-2026-12-17.md](../research/physics-rigid-body-roadmap-2026-12-17.md).

- [ ] **FORGE-RSCH-271** **Review / reconcile:** Boundaries and future gates (source line 48): Current rotating path is discrete, fixed-rate, single-thread and box-only.
- [ ] **FORGE-RSCH-272** **Review / reconcile:** Boundaries and future gates (source line 48): Next acceptance scene for rotating CCD: vary speed, angular speed and wall
- [ ] **FORGE-RSCH-273** **Review / reconcile:** Boundaries and future gates (source line 48): Next scale benchmark: separate collision detection, constraint solve and
- [ ] **FORGE-RSCH-274** **Review / reconcile:** Boundaries and future gates (source line 48): For durable replays explicitly version the simulation, command ordering,

## Historical engineering follow-up reconciliation

These records preserve unnumbered follow-ups without assuming the old status remains true. Historical repair details and the public issue register are not imported as a second bug tracker.

### BLACK_ENGINE_PR005M_JOINT_GRADIENT

Source: [BLACK_ENGINE_PR005M_JOINT_GRADIENT.md](BLACK_ENGINE_PR005M_JOINT_GRADIENT.md).

- [ ] **FORGE-HIST-001** **Review / reconcile:** Reconcile Decision and next work (source line 44) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### BLACK_ENGINE_PR005N_JOINT_EMPTY

Source: [BLACK_ENGINE_PR005N_JOINT_EMPTY.md](BLACK_ENGINE_PR005N_JOINT_EMPTY.md).

- [ ] **FORGE-HIST-002** **Review / reconcile:** Reconcile Decision and next work (source line 41) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### BLACK_ENGINE_RENDERER_FOUNDATIONS_V1

Source: [BLACK_ENGINE_RENDERER_FOUNDATIONS_V1.md](BLACK_ENGINE_RENDERER_FOUNDATIONS_V1.md).

- [ ] **FORGE-HIST-003** **Review / reconcile:** Reconcile Remaining work / roadmap (source line 35) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### BLACK_ENGINE_RENDERER_FOUNDATIONS_V2

Source: [BLACK_ENGINE_RENDERER_FOUNDATIONS_V2.md](BLACK_ENGINE_RENDERER_FOUNDATIONS_V2.md).

- [ ] **FORGE-HIST-004** **Review / reconcile:** Reconcile Remaining work (source line 41) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### BLACK_HORIZON_GI007_REGION_STREAMING

Source: [BLACK_HORIZON_GI007_REGION_STREAMING.md](BLACK_HORIZON_GI007_REGION_STREAMING.md).

- [ ] **FORGE-HIST-005** **Review / reconcile:** Reconcile Remaining work (source line 18) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### BLACK_HORIZON_H0_1A

Source: [BLACK_HORIZON_H0_1A.md](BLACK_HORIZON_H0_1A.md).

- [ ] **FORGE-HIST-006** **Review / reconcile:** Reconcile Immediate next step: H0.1B (source line 34) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### BLACK_HORIZON_H0_1B

Source: [BLACK_HORIZON_H0_1B.md](BLACK_HORIZON_H0_1B.md).

- [ ] **FORGE-HIST-007** **Review / reconcile:** Reconcile Known limits and next work (source line 71) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### BLACK_HORIZON_H0_1C_1

Source: [BLACK_HORIZON_H0_1C_1.md](BLACK_HORIZON_H0_1C_1.md).

- [ ] **FORGE-HIST-008** **Review / reconcile:** Reconcile Next work: H0.1C.2 — resource-binding layout contract (source line 46) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### BLACK_HORIZON_H0_1C_2

Source: [BLACK_HORIZON_H0_1C_2.md](BLACK_HORIZON_H0_1C_2.md).

- [ ] **FORGE-HIST-009** **Review / reconcile:** Reconcile Next task — H0.1C.3 (source line 95) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### BLACK_HORIZON_H0_2A

Source: [BLACK_HORIZON_H0_2A.md](BLACK_HORIZON_H0_2A.md).

- [ ] **FORGE-HIST-010** **Review / reconcile:** Reconcile Next task: H0.2B (source line 104) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### BLACK_HORIZON_H0_2B

Source: [BLACK_HORIZON_H0_2B.md](BLACK_HORIZON_H0_2B.md).

- [ ] **FORGE-HIST-011** **Review / reconcile:** Reconcile Deliberate limitations and next task (source line 140) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### BLACK_HORIZON_H0_2C_3A

Source: [BLACK_HORIZON_H0_2C_3A.md](BLACK_HORIZON_H0_2C_3A.md).

- [ ] **FORGE-HIST-012** **Review / reconcile:** Reconcile Remaining work (source line 65) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### BLACK_HORIZON_H3_6B_DUAL_HDR_DEPTH

Source: [BLACK_HORIZON_H3_6B_DUAL_HDR_DEPTH.md](BLACK_HORIZON_H3_6B_DUAL_HDR_DEPTH.md).

- [ ] **FORGE-HIST-013** **Review / reconcile:** Reconcile Next gate: H3.6B-006 (source line 32) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### BLACK_HORIZON_H3_6B_GRAPH_CONTRACT

Source: [BLACK_HORIZON_H3_6B_GRAPH_CONTRACT.md](BLACK_HORIZON_H3_6B_GRAPH_CONTRACT.md).

- [ ] **FORGE-HIST-014** **Review / reconcile:** Reconcile Next gate (source line 17) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### BLACK_HORIZON_H3_6B_SAMPLED_DEPTH

Source: [BLACK_HORIZON_H3_6B_SAMPLED_DEPTH.md](BLACK_HORIZON_H3_6B_SAMPLED_DEPTH.md).

- [ ] **FORGE-HIST-015** **Review / reconcile:** Reconcile Next gate (source line 21) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### BLACK_HORIZON_V1_SCOPE_CHARTER

Source: [BLACK_HORIZON_V1_SCOPE_CHARTER.md](BLACK_HORIZON_V1_SCOPE_CHARTER.md).

- [ ] **FORGE-HIST-016** **Review / reconcile:** Reconcile 12. Next task when coding resumes (source line 202) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### BLACK_VISUAL_GUARDIAN

Source: [BLACK_VISUAL_GUARDIAN.md](BLACK_VISUAL_GUARDIAN.md).

- [ ] **FORGE-HIST-017** **Review / reconcile:** Reconcile Limits and next work (source line 41) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### DOCUMENTATION_REVIEW_2026-12-30

Source: [DOCUMENTATION_REVIEW_2026-12-30.md](DOCUMENTATION_REVIEW_2026-12-30.md).

- [ ] **FORGE-HIST-018** **Review / reconcile:** Reconcile Limits and next step (source line 35) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

### REPOSITORY_CHECKPOINT_2026-11-23

Source: [REPOSITORY_CHECKPOINT_2026-11-23.md](REPOSITORY_CHECKPOINT_2026-11-23.md).

- [ ] **FORGE-HIST-019** **Review / reconcile:** Reconcile Exact next task (source line 56) with descendant commits; carry outstanding development/qualification work forward, leave individual defect IDs in Bug Towers.

## Operating rules

- The Forge tracks development work, research questions and qualification gates. [Bug Towers](PUBLIC_ISSUES.md) is a separate defect/audit register; [machine-readable issue register](PUBLIC_ISSUES.json). Do not copy its rows here or add its counts to Forge progress.
- One canonical status per Forge ID. Original source documents remain evidence and historical specifications. Use this file as the task roadmap from this checkpoint; link to an existing ID instead of inventing a duplicate implementation task.
- A historical unchecked row is not proof of missing implementation. A candidate is not an approved production feature. Before closing, record exact commit, scope, platform, test result, any skips or unsupported semantics, and links to evidence. Review semantic overlaps before assigning engineering work. No adjustment of bug status here.
- Preserve CPU reference and qualify GPU/OS/browser separately; no optional paid SDK or external service assumption. For unnumbered requests embedded in narrative, add stable Forge IDs after reviewing source/evidence, not by guessing a completion percentage.
- This consolidation is a source inventory, not an exhaustive semantic audit of every sentence in the repository. The source-scoped review packets intentionally cover prose and overlapping historical research that cannot be safely promoted to new independent tasks without reviewing current evidence.
