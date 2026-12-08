# Black Engine — Master Development Roadmap

## Public preview status (2026-12-08)

The public preview is available; roadmap entries below still describe development goals and acceptance gates. [Public preview guide](PUBLIC_PREVIEW.md).

Consolidated: 2026-12-01. Checkpoint: Black Horizon v31 / Station 04 v63. Status: local development, not release-qualified.

## Scope and inventory

- 746 tasks across 38 development areas: 291 original tasks in 21 areas, 215 earlier future tasks in 11 areas, and 240 new creative-toolchain tasks in 6 areas.
- P0: immediate blocker; P1: important development; P2: advanced feature; P3: longer-term expansion.
- Original IDs and priorities retained. Unchecked means implementation or qualification remains open, including partially implemented prototypes. The future section is a proposal, not an implementation claim.
- This consolidated backlog supplements existing design contracts and does not override the master plan.

## Renderer foundations checkpoint (2026-12-01, v4)

- Vulkan MRT, material G-buffer, per-pass timing, transient allocations and frame-graph hazards implemented in isolated native fixtures (v1/v2); v3 adds depth reconstruction and HDR direct PBR. V4 adds opt-in conservative 32x32 tiled lighting, about 60.5% fewer tile-light candidates, zero changed HDR pixels in two matched 720p/1080p pairs, 315,934 CPU oracle checks and 3/3 rebuilt targeted tests. Timing not consistently improved after CPU cost. [V4 evidence](BLACK_ENGINE_RENDERER_FOUNDATIONS_V4.md).
- RHI-1, RHI-2 and SHD-10 stay open: production integration, larger light lists, GPU depth-cluster assignment and D3D12 qualification remain pending. Next: scalable indexed light storage and bounded overflow, depth slicing, then separate shadow visibility and GI reconstruction.

## Current baseline and engineering rules

- Station 04 v63: 2,635,790 source triangles, 146,860 local GI triangles, zero degenerate triangles in latest export; 16 repaired views and 12 interior camera clearance checks passed. Full runtime collision qualification remains open.
- Repaired scene measured 25.420 ms median GPU time at 720p with tight static GI and local reflections, or about 39.3 GPU-equivalent FPS, not displayed FPS. Rejected five-ray footprint filter cost 44.521 ms and only partially softened the streak.
- Goal: sustainable native 1080p 120 FPS at comparable quality (8.333 ms/frame). No claim of Unreal superiority.
- Black Mesh 1.0 scoped static virtual geometry accepted. Full PBR streamed integration remains open. Static Vulkan GI and reflections are prototypes. Dynamic geometry, complete TAA, D3D12 parity and dense moving-cloud performance remain open.
- Historical repository inspection: 1,023 collapsed git status entries before research checkpoints. Renderer source baseline d85b696 predates current local implementation; first research-only checkpoint 6c6a409 has been pushed. No reset, clean, commit, push or release without explicit approval.
- Keep stable IDs, mark completed only with evidence, record dependencies, status, date and limitations. Preserve working reference implementations and rejected experiment evidence.
- Every implementation batch: inspect source/contracts, checkpoint, implement, compile, test, inspect native screenshots where applicable, benchmark warmed moving workloads with comparable settings, document results. Monitor GPU temperature. Keep Black Studio deferred until the rendering foundations are ready.

## Suggested dependency order

1. LAB / REL / OPS: evidence, baseline snapshots and known failures; ENV visual defect repairs.
2. RHI-1/2 and PERF-1/2 before GI-2/3/4 and REF-1/2; then BU motion and reconstruction.
3. BM-1/2 before expanded virtualized geometry integration, material and lighting parity.
4. ATM / CLOUD / FOG / WORLD: scalable planetary rendering and moving-workload qualification.
5. ASSET / CORE / PHYS / FX: gameplay and content foundations; then STUDIO.
6. REL: public release and matched comparative benchmarks.

## Area index

| Area | Tasks | Scope |
|---|---:|---|
| ENV - Project Horizon — environment and visual quality | 20 | Original |
| GI - Black Horizon — global illumination | 17 | Original |
| REF - Real-time reflections and transparency | 13 | Original |
| SHD - Lighting and virtualized shadows | 14 | Original |
| MAT - Next-generation PBR materials | 15 | Original |
| BM - Black Mesh — virtualized geometry | 16 | Original |
| BU - Black Upscale — temporal rendering | 13 | Original |
| ATM - Physical atmosphere and sky | 12 | Original |
| CLOUD - Planetary volumetric clouds | 14 | Original |
| FOG - Fog and volumetric effects | 11 | Original |
| POST - Cinematic post-processing | 10 | Original |
| WORLD - Terrain, vegetation and large worlds | 15 | Original |
| RHI - Renderer and GPU infrastructure | 16 | Original |
| PERF - Performance — Road to 120 FPS | 15 | Original |
| ASSET - Asset pipeline and scene management | 13 | Original |
| PHYS - Black Rupture — physics and destruction | 11 | Original |
| FX - Black Matter — particles and VFX | 8 | Original |
| CORE - Gameplay, animation and audio | 13 | Original |
| STUDIO - Black Studio — visual editor (deferred) | 14 | Original |
| LAB - Black Lab, AI tools and automated testing | 13 | Original |
| REL - Platform support, documentation and release | 18 | Original |
| VIS - Expanded visual quality and accessibility | 20 | Future |
| RT - Advanced light transport research | 18 | Future |
| GPU - Advanced GPU and rendering research | 20 | Future |
| DATA - Asset scalability and content build | 19 | Future |
| SIM - Simulation and runtime systems | 20 | Future |
| NET - Networking and online services | 14 | Future |
| EDIT - Advanced creator workflow | 20 | Future |
| PORT - Future platform and deployment | 19 | Future |
| OPS - Reliability, engineering governance and release expansion | 25 | Future |
| AI - AI-assisted development and scene diagnostics | 20 | Future |
| DEMO - Showcases, benchmarks and acceptance | 20 | Future |
| CINE - Black Cinema — cinematic sequencer and timeline | 41 | Creative expansion |
| ANIM - Animation runtime, rigging and character tools | 33 | Creative expansion |
| PROC - Code-first procedural 3D modeling and geometry generation | 49 | Creative expansion |
| AIM - AI model integration, generators and engine control | 47 | Creative expansion |
| D2 - 2D game engine and hybrid 2D/3D rendering | 39 | Creative expansion |
| A2 - 2D animation, motion graphics and hybrid cinematics | 31 | Creative expansion |

**Priority totals:** 31 P0, 356 P1, 278 P2, 81 P3.

## Original roadmap

## 1. Project Horizon — environment and visual quality (ENV)

- [ ] **ENV-1** [P0] Fix unnatural GI streaks on floors, walls and ceilings
- [ ] **ENV-2** [P0] Audit all furniture and prop collisions
- [ ] **ENV-3** [P1] Improve bedding, pillows, blankets and mattresses
- [ ] **ENV-4** [P1] Add realistic fabric textures and stitching
- [ ] **ENV-5** [P1] Improve chairs, desks, cabinets and equipment models
- [ ] **ENV-6** [P1] Add realistic wear, scratches, dust and fingerprints
- [ ] **ENV-7** [P1] Fix stretched textures and incorrect UV proportions
- [ ] **ENV-8** [P1] Improve indoor plant geometry and leaf shading
- [ ] **ENV-9** [P1] Improve wall and ceiling architectural detail
- [ ] **ENV-10** [P1] Furnish empty rooms and corridors
- [ ] **ENV-11** [P1] Add skirting boards, switches, sockets and cable conduits
- [ ] **ENV-12** [P1] Improve ventilation ducts and ceiling fixtures
- [ ] **ENV-13** [P1] Improve exterior walls, entrances and roofing
- [ ] **ENV-14** [P1] Improve solar panels and electrical infrastructure
- [ ] **ENV-15** [P1] Reduce repetitive ground and mountain textures
- [ ] **ENV-16** [P1] Improve trees, rocks, grass and undergrowth
- [ ] **ENV-17** [P1] Add believable paths and outdoor working areas
- [ ] **ENV-18** [P1] Improve environmental storytelling and personal belongings
- [ ] **ENV-19** [P2] Add operational equipment displays and animations
- [ ] **ENV-20** [P2] Build additional interior and outdoor showcase scenes

## 2. Black Horizon — global illumination (GI)

- [ ] **GI-1** [P0] Eliminate hard probe-visibility discontinuities
- [ ] **GI-2** [P0] Implement dedicated reduced-resolution GI evaluation
- [ ] **GI-3** [P0] Implement depth and normal-aware GI reconstruction
- [ ] **GI-4** [P0] Profile expensive GI shader stages independently
- [ ] **GI-5** [P1] Implement temporal GI accumulation and history rejection
- [ ] **GI-6** [P1] Improve probe placement near walls and floors
- [ ] **GI-7** [P1] Prevent light leakage through thin geometry
- [ ] **GI-8** [P1] Improve irradiance interpolation and energy conservation
- [ ] **GI-9** [P1] Optimize GI cache memory and fallback traversal
- [ ] **GI-10** [P1] Support moving objects in optimized GI
- [ ] **GI-11** [P1] Support real-time changes to lights
- [ ] **GI-12** [P1] Improve multiple-bounce indirect lighting
- [ ] **GI-13** [P1] Implement scalable GI across larger environments
- [ ] **GI-14** [P2] Investigate surface-cache and radiance-cache architecture
- [ ] **GI-15** [P2] Investigate hardware-accelerated GI ray queries
- [ ] **GI-16** [P2] Implement high-quality path-traced reference mode
- [ ] **GI-17** [P0] Port optimized GI features to D3D12

## 3. Real-time reflections and transparency (REF)

- [ ] **REF-1** [P0] Move reflections out of expensive full-resolution material shaders
- [ ] **REF-2** [P1] Implement depth-aware reflection reconstruction
- [ ] **REF-3** [P1] Implement roughness-aware reflection filtering
- [ ] **REF-4** [P1] Improve secondary-hit material and texture shading
- [ ] **REF-5** [P1] Support moving geometry in reflections
- [ ] **REF-6** [P1] Implement temporal reflection denoising
- [ ] **REF-7** [P1] Improve glass transmission and Fresnel response
- [ ] **REF-8** [P1] Implement physically plausible refraction
- [ ] **REF-9** [P1] Support transparent surfaces in GI and weather
- [ ] **REF-10** [P1] Fix transparency sorting and coverage policies
- [ ] **REF-11** [P2] Implement screen-space reflection fallback
- [ ] **REF-12** [P2] Investigate hardware ray-traced reflections
- [ ] **REF-13** [P1] Validate reflections and transparency on both native APIs

## 4. Lighting and virtualized shadows (SHD)

- [ ] **SHD-1** [P0] Reduce advanced soft-shadow GPU cost
- [ ] **SHD-2** [P1] Implement realistic contact-hardening shadows
- [ ] **SHD-3** [P1] Implement screen-space contact shadows
- [ ] **SHD-4** [P1] Fix point-light cubemap seam filtering
- [ ] **SHD-5** [P1] Improve shadow bias and eliminate acne
- [ ] **SHD-6** [P1] Eliminate detached and floating shadows
- [ ] **SHD-7** [P1] Improve virtualized shadow page allocation
- [ ] **SHD-8** [P1] Improve shadow cache invalidation for moving casters
- [ ] **SHD-9** [P1] Optimize shadow draw submission and caster culling
- [ ] **SHD-10** [P1] Improve clustered light assignment
- [ ] **SHD-11** [P1] Support larger numbers of shadow-casting lights
- [ ] **SHD-12** [P1] Improve physical lighting units and exposure calibration
- [ ] **SHD-13** [P2] Implement area lights and realistic fixture emission
- [ ] **SHD-14** [P2] Support IES light profiles

## 5. Next-generation PBR materials (MAT)

- [ ] **MAT-1** [P1] Calibrate physically based BRDF against reference renders
- [ ] **MAT-2** [P1] Improve dielectric and metallic shading
- [ ] **MAT-3** [P1] Implement physically filtered GGX image-based lighting
- [ ] **MAT-4** [P1] Improve normal-map quality and tangent-space correctness
- [ ] **MAT-5** [P1] Improve texture mipmapping and anisotropic filtering
- [ ] **MAT-6** [P1] Add specular anti-aliasing
- [ ] **MAT-7** [P1] Build reusable realistic material library
- [ ] **MAT-8** [P1] Improve material instance parameters and inheritance
- [ ] **MAT-9** [P1] Implement fabric sheen and microfibers
- [ ] **MAT-10** [P2] Implement clear-coat shading
- [ ] **MAT-11** [P2] Implement anisotropic brushed-metal shading
- [ ] **MAT-12** [P2] Implement subsurface scattering
- [ ] **MAT-13** [P2] Implement parallax and relief mapping
- [ ] **MAT-14** [P2] Implement layered materials, dirt and wetness
- [ ] **MAT-15** [P2] Implement efficient decals

## 6. Black Mesh — virtualized geometry (BM)

- [ ] **BM-1** [P0] Unify native PBR rendering with streamed Black Mesh geometry
- [ ] **BM-2** [P0] Implement actual streamed LOD selection in Project Horizon
- [ ] **BM-3** [P1] Improve GPU cluster-frontier selection
- [ ] **BM-4** [P1] Improve hierarchical occlusion culling
- [ ] **BM-5** [P1] Optimize cluster sizes and page organization
- [ ] **BM-6** [P1] Reduce CPU draw preparation overhead
- [ ] **BM-7** [P1] Improve page-request prioritization and prefetching
- [ ] **BM-8** [P1] Optimize GPU page-cache memory usage
- [ ] **BM-9** [P1] Improve LOD transitions and eliminate popping
- [ ] **BM-10** [P1] Validate unique high-density photogrammetry geometry
- [ ] **BM-11** [P1] Improve complex topology and seam handling
- [ ] **BM-12** [P1] Support alpha-tested vegetation
- [ ] **BM-13** [P2] Support animated and deformable geometry
- [ ] **BM-14** [P2] Support displacement and adaptive tessellation
- [ ] **BM-15** [P2] Support world-scale geometry streaming
- [ ] **BM-16** [P2] Integrate virtualized geometry with GI and shadows

## 7. Black Upscale — temporal rendering (BU)

- [ ] **BU-1** [P0] Implement subpixel projection jitter
- [ ] **BU-2** [P0] Correct jitter-sensitive GI, shadow and weather reconstruction
- [ ] **BU-3** [P1] Implement per-object motion vectors
- [ ] **BU-4** [P1] Improve depth-based disocclusion detection
- [ ] **BU-5** [P1] Implement reactive material masks
- [ ] **BU-6** [P1] Reduce temporal ghosting
- [ ] **BU-7** [P1] Reduce foliage and fine-detail shimmering
- [ ] **BU-8** [P1] Complete production TAA
- [ ] **BU-9** [P1] Implement temporal upscaling
- [ ] **BU-10** [P1] Implement dynamic resolution scaling
- [ ] **BU-11** [P2] Improve reconstruction sharpening
- [ ] **BU-12** [P2] Investigate motion-compensated frame generation
- [ ] **BU-13** [P1] Benchmark temporal reconstruction against native resolution

## 8. Physical atmosphere and sky (ATM)

- [ ] **ATM-1** [P1] Improve atmospheric scattering accuracy
- [ ] **ATM-2** [P1] Improve aerial perspective across all materials
- [ ] **ATM-3** [P1] Optimize atmosphere LUT generation and refresh
- [ ] **ATM-4** [P1] Improve atmosphere cache reuse during camera movement
- [ ] **ATM-5** [P1] Fix ground-to-space visual transitions
- [ ] **ATM-6** [P1] Improve horizon and lower-hemisphere rendering
- [ ] **ATM-7** [P1] Unify atmosphere, clouds and fog transport
- [ ] **ATM-8** [P1] Improve atmospheric Sun and sky irradiance
- [ ] **ATM-9** [P2] Implement physically plausible night sky
- [ ] **ATM-10** [P2] Improve sunrise, sunset and twilight
- [ ] **ATM-11** [P2] Add Moon and star rendering
- [ ] **ATM-12** [P2] Implement planetary atmosphere presets

## 9. Planetary volumetric clouds (CLOUD)

- [ ] **CLOUD-1** [P0] Optimize dense moving-cloud GPU performance
- [ ] **CLOUD-2** [P0] Fix unexplained Vulkan HDR determinism failures
- [ ] **CLOUD-3** [P1] Implement hierarchical empty-space skipping
- [ ] **CLOUD-4** [P1] Improve adaptive cloud ray marching
- [ ] **CLOUD-5** [P1] Optimize cloud sunlight transport reuse
- [ ] **CLOUD-6** [P1] Improve cloud temporal reconstruction
- [ ] **CLOUD-7** [P1] Improve cloud self-shadowing and multiple scattering
- [ ] **CLOUD-8** [P1] Improve cloud appearance from above and below
- [ ] **CLOUD-9** [P1] Eliminate temporal flickering and cloud-edge artifacts
- [ ] **CLOUD-10** [P1] Implement world-space weather maps
- [ ] **CLOUD-11** [P1] Implement scalable planetary cloud layers
- [ ] **CLOUD-12** [P2] Improve cumulus, stratus and cirrus providers
- [ ] **CLOUD-13** [P2] Implement cloud shadows on terrain and buildings
- [ ] **CLOUD-14** [P2] Implement storm clouds and dynamic weather fronts

## 10. Fog and volumetric effects (FOG)

- [ ] **FOG-1** [P1] Finish production exponential height fog
- [ ] **FOG-2** [P1] Fix fog blending at geometry and sky boundaries
- [ ] **FOG-3** [P1] Improve local fog volumes
- [ ] **FOG-4** [P1] Implement efficient froxel-based volumetric lighting
- [ ] **FOG-5** [P1] Improve volumetric fog shadows
- [ ] **FOG-6** [P1] Support multiple overlapping fog layers
- [ ] **FOG-7** [P1] Integrate fog with glass and transparent materials
- [ ] **FOG-8** [P2] Implement realistic light shafts
- [ ] **FOG-9** [P2] Implement indoor dust and atmospheric haze
- [ ] **FOG-10** [P2] Implement scalable smoke volumes
- [ ] **FOG-11** [P2] Add fog and cloud quality presets

## 11. Cinematic post-processing (POST)

- [ ] **POST-1** [P1] Implement proper multiresolution HDR bloom
- [ ] **POST-2** [P1] Implement histogram-based automatic exposure
- [ ] **POST-3** [P1] Improve filmic tone mapping and highlight rolloff
- [ ] **POST-4** [P1] Implement color grading and LUT support
- [ ] **POST-5** [P1] Validate HDR and SDR color-space handling
- [ ] **POST-6** [P2] Implement depth of field
- [ ] **POST-7** [P2] Implement motion blur
- [ ] **POST-8** [P2] Implement physically inspired lens flare
- [ ] **POST-9** [P2] Implement cinematic camera controls
- [ ] **POST-10** [P2] Implement screenshot and cinematic sequence tools

## 12. Terrain, vegetation and large worlds (WORLD)

- [ ] **WORLD-1** [P1] Improve terrain material blending
- [ ] **WORLD-2** [P1] Implement slope and altitude-aware terrain textures
- [ ] **WORLD-3** [P1] Reduce visible texture tiling
- [ ] **WORLD-4** [P1] Improve vegetation distribution and grounding
- [ ] **WORLD-5** [P1] Implement vegetation instancing and GPU culling
- [ ] **WORLD-6** [P2] Implement vegetation wind animation
- [ ] **WORLD-7** [P2] Implement terrain virtual textures
- [ ] **WORLD-8** [P2] Implement terrain editing and sculpting
- [ ] **WORLD-9** [P2] Implement world partition and streaming
- [ ] **WORLD-10** [P2] Implement large-world coordinate precision
- [ ] **WORLD-11** [P2] Implement planetary terrain LOD
- [ ] **WORLD-12** [P2] Implement biome and ecosystem generation
- [ ] **WORLD-13** [P2] Implement rivers, lakes and oceans
- [ ] **WORLD-14** [P2] Implement water waves, foam and underwater shading
- [ ] **WORLD-15** [P2] Implement snow, rain and wet surfaces

## 13. Renderer and GPU infrastructure (RHI)

- [ ] **RHI-1** [P0] Implement multiple render targets and G-buffer support
- [ ] **RHI-2** [P0] Expand FrameGraph for dedicated lighting passes
- [ ] **RHI-3** [P0] Fix intermittent D3D12 resource teardown crashes
- [ ] **RHI-4** [P1] Improve descriptor allocation and resource binding
- [ ] **RHI-5** [P1] Replace rigid shader source matching with reflection-based pipelines
- [ ] **RHI-6** [P1] Improve pipeline and shader caching
- [ ] **RHI-7** [P1] Implement efficient transient resource allocation
- [ ] **RHI-8** [P1] Improve GPU buffer and texture memory management
- [ ] **RHI-9** [P1] Optimize barriers, synchronization and resource transitions
- [ ] **RHI-10** [P1] Improve depth prepass and early-Z policy
- [ ] **RHI-11** [P1] Implement multithreaded command recording
- [ ] **RHI-12** [P1] Investigate asynchronous compute scheduling
- [ ] **RHI-13** [P1] Improve bindless and GPU-driven rendering infrastructure
- [ ] **RHI-14** [P1] Improve GPU device-loss recovery
- [ ] **RHI-15** [P2] Implement scalable render quality presets
- [ ] **RHI-16** [P2] Expand hardware ray-tracing RHI support

## 14. Performance — Road to 120 FPS (PERF)

- [ ] **PERF-1** [P0] Establish repeatable native 1080p performance baseline
- [ ] **PERF-2** [P0] Add individual GPU timing scopes for all expensive passes
- [ ] **PERF-3** [P0] Reduce GI cost toward production frame budget
- [ ] **PERF-4** [P0] Reduce reflection cost toward production frame budget
- [ ] **PERF-5** [P0] Optimize moving dense-cloud workloads
- [ ] **PERF-6** [P1] Reduce frame-time spikes and improve p95/p99 latency
- [ ] **PERF-7** [P1] Optimize CPU scene and render submission
- [ ] **PERF-8** [P1] Reduce VRAM consumption
- [ ] **PERF-9** [P1] Improve thermal efficiency and sustained laptop performance
- [ ] **PERF-10** [P1] Benchmark at 720p, 1080p, 1440p and 4K
- [ ] **PERF-11** [P1] Measure moving-camera rather than stationary-only performance
- [ ] **PERF-12** [P1] Test large scenes containing unique geometry
- [ ] **PERF-13** [P1] Validate sustained native 1080p 120 FPS
- [ ] **PERF-14** [P2] Benchmark fairly against equivalent Unreal Engine scenes
- [ ] **PERF-15** [P2] Optimize for lower-end integrated GPUs

## 15. Asset pipeline and scene management (ASSET)

- [ ] **ASSET-1** [P1] Expand GLB/glTF primitive and node support
- [ ] **ASSET-2** [P1] Support broader texture formats and compression
- [ ] **ASSET-3** [P1] Improve OBJ/MTL material import
- [ ] **ASSET-4** [P1] Support imported skeletons and animations
- [ ] **ASSET-5** [P1] Implement automatic texture validation
- [ ] **ASSET-6** [P1] Implement automatic UV and geometry defect detection
- [ ] **ASSET-7** [P1] Improve asset dependency tracking
- [ ] **ASSET-8** [P1] Implement asset versioning and stable identifiers
- [ ] **ASSET-9** [P1] Improve scene serialization and migrations
- [ ] **ASSET-10** [P1] Implement asset hot reload
- [ ] **ASSET-11** [P2] Implement reusable prefabs
- [ ] **ASSET-12** [P2] Implement asset cooking and game packaging
- [ ] **ASSET-13** [P2] Implement broader format import, including FBX

## 16. Black Rupture — physics and destruction (PHYS)

- [ ] **PHYS-1** [P2] Implement runtime collision detection
- [ ] **PHYS-2** [P2] Implement broad-phase spatial acceleration
- [ ] **PHYS-3** [P2] Implement rigid-body dynamics
- [ ] **PHYS-4** [P2] Implement stable contact resolution and friction
- [ ] **PHYS-5** [P2] Implement character controller and stair traversal
- [ ] **PHYS-6** [P2] Implement continuous collision detection
- [ ] **PHYS-7** [P2] Implement joints, constraints and ragdolls
- [ ] **PHYS-8** [P3] Implement stress simulation and fracture
- [ ] **PHYS-9** [P3] Implement destructible environments
- [ ] **PHYS-10** [P3] Implement vehicle physics
- [ ] **PHYS-11** [P3] Investigate cloth and soft-body simulation

## 17. Black Matter — particles and VFX (FX)

- [ ] **FX-1** [P2] Implement GPU particle simulation
- [ ] **FX-2** [P2] Implement particle emitters and lifetime controls
- [ ] **FX-3** [P2] Implement particle collisions
- [ ] **FX-4** [P2] Implement sparks, dust, smoke and fire effects
- [ ] **FX-5** [P2] Implement particle lighting
- [ ] **FX-6** [P2] Implement particle sorting and transparency
- [ ] **FX-7** [P3] Implement fluid simulation
- [ ] **FX-8** [P3] Implement visual particle graph authoring

## 18. Gameplay, animation and audio (CORE)

- [ ] **CORE-1** [P2] Improve entity-component system scalability
- [ ] **CORE-2** [P2] Implement hierarchical scene transforms
- [ ] **CORE-3** [P2] Implement input action mapping
- [ ] **CORE-4** [P2] Implement gameplay scripting and API bindings
- [ ] **CORE-5** [P2] Implement skeletal animation runtime
- [ ] **CORE-6** [P2] Implement animation blending and state machines
- [ ] **CORE-7** [P2] Implement inverse kinematics
- [ ] **CORE-8** [P2] Implement 3D spatial audio
- [ ] **CORE-9** [P2] Implement audio occlusion and environmental acoustics
- [ ] **CORE-10** [P2] Implement navigation meshes and pathfinding
- [ ] **CORE-11** [P3] Implement multiplayer replication
- [ ] **CORE-12** [P3] Implement deterministic simulation and replay
- [ ] **CORE-13** [P3] Implement UI widgets for game applications

## 19. Black Studio — visual editor (deferred) (STUDIO)

- [ ] **STUDIO-1** [P2] Implement editor application and viewport
- [ ] **STUDIO-2** [P2] Implement scene hierarchy and object inspector
- [ ] **STUDIO-3** [P2] Implement transform gizmos and snapping
- [ ] **STUDIO-4** [P2] Implement undo and redo
- [ ] **STUDIO-5** [P2] Implement asset browser
- [ ] **STUDIO-6** [P2] Implement drag-and-drop scene authoring
- [ ] **STUDIO-7** [P2] Implement material editing
- [ ] **STUDIO-8** [P2] Implement lighting and weather editing
- [ ] **STUDIO-9** [P2] Implement terrain and foliage editing
- [ ] **STUDIO-10** [P2] Implement editor save/load and autosave
- [ ] **STUDIO-11** [P3] Implement visual material graph
- [ ] **STUDIO-12** [P3] Implement animation timeline
- [ ] **STUDIO-13** [P3] Implement visual gameplay scripting
- [ ] **STUDIO-14** [P3] Implement play-in-editor and game export

## 20. Black Lab, AI tools and automated testing (LAB)

- [ ] **LAB-1** [P0] Expand automatic screenshot defect detection
- [ ] **LAB-2** [P0] Add reproducible full-scene visual regression suites
- [ ] **LAB-3** [P1] Automate object intersection and support checks
- [ ] **LAB-4** [P1] Automate camera clearance and navigation route checks
- [ ] **LAB-5** [P1] Improve BlackBridge scene inspection and editing tools
- [ ] **LAB-6** [P1] Improve live engine control and diagnostics
- [ ] **LAB-7** [P1] Implement depth, normal, material and object-ID capture
- [ ] **LAB-8** [P1] Implement GPU pixel ancestry diagnostics
- [ ] **LAB-9** [P1] Expand numerical CPU/GPU rendering oracles
- [ ] **LAB-10** [P1] Implement automated performance regression gates
- [ ] **LAB-11** [P1] Implement cross-API image comparison automation
- [ ] **LAB-12** [P1] Improve crash and GPU fault diagnostics
- [ ] **LAB-13** [P2] Implement AI-assisted constrained scene placement

## 21. Platform support, documentation and release (REL)

- [ ] **REL-1** [P0] Reconcile README and outdated roadmap documents
- [ ] **REL-2** [P0] Audit and organize the 1,023 working-tree status entries
- [ ] **REL-3** [P0] Resolve known intermittent Vulkan and D3D12 failures
- [ ] **REL-4** [P0] Run fresh full Debug and Release regression suites
- [ ] **REL-5** [P1] Complete Vulkan/D3D12 feature parity
- [ ] **REL-6** [P1] Validate legacy Direct3D and OpenGL fallbacks
- [ ] **REL-7** [P1] Audit WebGL and WebGPU compatibility
- [ ] **REL-8** [P1] Expand AMD, Intel and NVIDIA hardware testing
- [ ] **REL-9** [P1] Audit third-party assets and license compliance
- [ ] **REL-10** [P1] Audit resource leaks and importer security
- [ ] **REL-11** [P1] Improve installation and reproducible builds
- [ ] **REL-12** [P1] Write developer API and architecture documentation
- [ ] **REL-13** [P1] Create sample projects and tutorials
- [ ] **REL-14** [P1] Prepare organized reviewable commits and release notes
- [ ] **REL-15** [P1] Establish CI build and test matrix
- [ ] **REL-16** [P2] Choose and apply appropriate open-source licensing
- [ ] **REL-17** [P2] Prepare public repository and release packages
- [ ] **REL-18** [P2] Qualify first public engine release


---

# Extended future roadmap

Proposed research and implementation packages, subject to dependency review and measured feasibility before activation.

## 22. Expanded visual quality and accessibility (VIS)

- [ ] **VIS-1** [P1] Build calibrated material and color reference charts
- [ ] **VIS-2** [P1] Implement automated UV stretch heatmaps and texel-density checks
- [ ] **VIS-3** [P1] Build weathered architectural trim and modular construction kits
- [ ] **VIS-4** [P1] Add believable seams, fasteners, gaskets and maintenance labels
- [ ] **VIS-5** [P1] Validate door swing clearance and furniture access zones
- [ ] **VIS-6** [P1] Fix floating props using support-contact tests
- [ ] **VIS-7** [P1] Add lighting fixture emissive area geometry
- [ ] **VIS-8** [P1] Add exterior drainage, service access and safety railings
- [ ] **VIS-9** [P2] Add procedural aging masks and localized grime
- [ ] **VIS-10** [P2] Build reference lighting scenes for indoor, outdoor and mixed exposure
- [ ] **VIS-11** [P2] Develop scalable real-time vegetation translucency
- [ ] **VIS-12** [P2] Add believable fabric folds and baked wrinkle maps
- [ ] **VIS-13** [P2] Develop hair and fur rendering
- [ ] **VIS-14** [P2] Develop eye, skin and layered character shading
- [ ] **VIS-15** [P2] Add accessibility-safe high-contrast and color-vision UI modes
- [ ] **VIS-16** [P3] Add artist-controlled stylized rendering modes
- [ ] **VIS-17** [P3] Build a cinematic character showcase
- [ ] **VIS-18** [P3] Build a physically calibrated automotive showcase
- [ ] **VIS-19** [P3] Build a dense city showcase
- [ ] **VIS-20** [P3] Build a planetary orbital-to-surface showcase

## 23. Advanced light transport research (RT)

- [ ] **RT-1** [P2] Compare DDGI, radiance cascades and surfel-based GI on identical scenes
- [ ] **RT-2** [P2] Investigate GPU BVH construction and refitting
- [ ] **RT-3** [P2] Investigate quantized acceleration structures and traversal bandwidth
- [ ] **RT-4** [P2] Research reservoir-based direct-light sampling
- [ ] **RT-5** [P2] Research reservoir-based indirect-light sampling
- [ ] **RT-6** [P2] Implement spatiotemporal variance estimation
- [ ] **RT-7** [P2] Investigate adaptive sampling driven by estimated error
- [ ] **RT-8** [P2] Investigate multiple importance sampling for environment and emissive lights
- [ ] **RT-9** [P2] Develop reference denoiser and separate diffuse/specular history
- [ ] **RT-10** [P2] Benchmark ray query versus software BVH paths
- [ ] **RT-11** [P2] Integrate dynamic emissive geometry lighting
- [ ] **RT-12** [P2] Develop robust probe relocation and classification
- [ ] **RT-13** [P2] Research directional irradiance encoding and compression
- [ ] **RT-14** [P3] Develop offline path tracer with progressive accumulation
- [ ] **RT-15** [P3] Add reference participating-media transport and spectral experiments
- [ ] **RT-16** [P3] Investigate caustics and complex transmission
- [ ] **RT-17** [P3] Investigate neural radiance caching under bounded quality and memory gates
- [ ] **RT-18** [P3] Explore hybrid raster/ray-traced render presets

## 24. Advanced GPU and rendering research (GPU)

- [ ] **GPU-1** [P1] Add GPU-driven visibility buffer prototype with material resolve
- [ ] **GPU-2** [P1] Evaluate depth pyramid cost and accuracy at odd resolutions
- [ ] **GPU-3** [P1] Add texture residency telemetry and budget enforcement
- [ ] **GPU-4** [P1] Build draw/dispatch validation and GPU-side bounds checks
- [ ] **GPU-5** [P1] Add per-pass shader occupancy and bandwidth profiling workflow
- [ ] **GPU-6** [P1] Investigate frame pacing and swapchain latency
- [ ] **GPU-7** [P2] Implement compact material and instance tables
- [ ] **GPU-8** [P2] Investigate mesh shaders with conventional fallback
- [ ] **GPU-9** [P2] Investigate task/mesh shader-based cluster dispatch
- [ ] **GPU-10** [P2] Investigate sparse resources and tiled texture residency
- [ ] **GPU-11** [P2] Implement GPU memory defragmentation and streaming budgets
- [ ] **GPU-12** [P2] Investigate work graphs where supported
- [ ] **GPU-13** [P2] Add variable-rate shading with edge and temporal quality gates
- [ ] **GPU-14** [P2] Evaluate FP16 and mixed precision against FP32 reference
- [ ] **GPU-15** [P2] Add pipeline prewarming and asynchronous compilation
- [ ] **GPU-16** [P2] Add shader permutation budget and dead-variant reporting
- [ ] **GPU-17** [P2] Support robust multi-window and multi-view rendering
- [ ] **GPU-18** [P3] Investigate foveated rendering
- [ ] **GPU-19** [P3] Investigate explicit multi-GPU scheduling only if justified
- [ ] **GPU-20** [P3] Explore software rasterization of microtriangles

## 25. Asset scalability and content build (DATA)

- [ ] **DATA-1** [P1] Define canonical asset coordinate, units and naming conventions
- [ ] **DATA-2** [P1] Add asset provenance, hashes and license metadata
- [ ] **DATA-3** [P1] Add deterministic import manifests and reproducible conversion
- [ ] **DATA-4** [P1] Add malformed asset corpus and parser fuzz tests
- [ ] **DATA-5** [P1] Add mesh repair and non-manifold diagnostics
- [ ] **DATA-6** [P1] Add incremental content cache and dependency invalidation
- [ ] **DATA-7** [P1] Add texture channel packing and color-space checks
- [ ] **DATA-8** [P1] Add image mip generation quality tests
- [ ] **DATA-9** [P2] Add KTX2/Basis Universal and GPU format transcoding
- [ ] **DATA-10** [P2] Add mesh compression and streaming-friendly binary assets
- [ ] **DATA-11** [P2] Add texture streaming with per-material priorities
- [ ] **DATA-12** [P2] Add content-addressed asset storage
- [ ] **DATA-13** [P2] Add import presets for photogrammetry, CAD and foliage
- [ ] **DATA-14** [P2] Add procedural material baking tools
- [ ] **DATA-15** [P2] Add scene templates and prefab overrides
- [ ] **DATA-16** [P2] Add packaging of platform-specific cooked content
- [ ] **DATA-17** [P3] Add distributed asset baking and build cache
- [ ] **DATA-18** [P3] Add plugin-defined importer contracts
- [ ] **DATA-19** [P3] Add large-content migration and rollback tools

## 26. Simulation and runtime systems (SIM)

- [ ] **SIM-1** [P2] Define fixed timestep and interpolation contracts
- [ ] **SIM-2** [P2] Add spatial queries and collision layer filtering
- [ ] **SIM-3** [P2] Add triggers and overlap events
- [ ] **SIM-4** [P2] Add kinematic platforms and moving obstacles
- [ ] **SIM-5** [P2] Add physical material properties
- [ ] **SIM-6** [P2] Add buoyancy and fluid interaction
- [ ] **SIM-7** [P2] Add navigation obstacle updates and off-mesh links
- [ ] **SIM-8** [P2] Add animation retargeting and root motion
- [ ] **SIM-9** [P2] Add animation events and pose caching
- [ ] **SIM-10** [P2] Add facial animation and blend shapes
- [ ] **SIM-11** [P2] Add crowd movement and avoidance
- [ ] **SIM-12** [P2] Add behavior trees and utility AI
- [ ] **SIM-13** [P2] Add save-game serialization and versioning
- [ ] **SIM-14** [P2] Add input rebinding and controller support
- [ ] **SIM-15** [P2] Add local multiplayer input separation
- [ ] **SIM-16** [P2] Add resource-aware audio streaming and mixing
- [ ] **SIM-17** [P2] Add audio buses, effects and voice prioritization
- [ ] **SIM-18** [P3] Add procedural animation and motion matching research
- [ ] **SIM-19** [P3] Add deterministic rollback networking research
- [ ] **SIM-20** [P3] Add large-scale crowd simulation

## 27. Networking and online services (NET)

- [ ] **NET-1** [P3] Define replication authority and ownership contracts
- [ ] **NET-2** [P3] Implement transport abstraction and reliable/unreliable channels
- [ ] **NET-3** [P3] Implement snapshots, interpolation and prediction
- [ ] **NET-4** [P3] Implement server reconciliation
- [ ] **NET-5** [P3] Implement interest management and relevance filtering
- [ ] **NET-6** [P3] Implement bandwidth budgets and packet loss simulation
- [ ] **NET-7** [P3] Add headless dedicated server build
- [ ] **NET-8** [P3] Implement session discovery and connection lifecycle
- [ ] **NET-9** [P3] Add reconnect and graceful disconnect behavior
- [ ] **NET-10** [P3] Add network protocol versioning
- [ ] **NET-11** [P3] Add input validation and abuse-resistant server boundaries
- [ ] **NET-12** [P3] Add network replay and debugging tools
- [ ] **NET-13** [P3] Add latency and jitter regression tests
- [ ] **NET-14** [P3] Add multiplayer sample and deployment documentation

## 28. Advanced creator workflow (EDIT)

- [ ] **EDIT-1** [P2] Add editor selection and picking with object IDs
- [ ] **EDIT-2** [P2] Add multi-selection and hierarchy reparenting
- [ ] **EDIT-3** [P2] Add property editing with validated transactions
- [ ] **EDIT-4** [P2] Add prefab instance override inspection
- [ ] **EDIT-5** [P2] Add scene search and filtering
- [ ] **EDIT-6** [P2] Add editor camera bookmarks
- [ ] **EDIT-7** [P2] Add asset thumbnail generation
- [ ] **EDIT-8** [P2] Add light, shadow and GI debug view toggles
- [ ] **EDIT-9** [P2] Add real-time GPU/CPU profiler panels
- [ ] **EDIT-10** [P2] Add scene validation and issue navigation
- [ ] **EDIT-11** [P2] Add editor theme, localization and keyboard shortcuts
- [ ] **EDIT-12** [P2] Add dockable panels and workspace layouts
- [ ] **EDIT-13** [P2] Add crash-safe autosave and recovery
- [ ] **EDIT-14** [P2] Add bulk asset operations with undo
- [ ] **EDIT-15** [P3] Add node-based shader authoring with compilation diagnostics
- [ ] **EDIT-16** [P3] Add sequencer with keyframes and camera cuts
- [ ] **EDIT-17** [P3] Add cinematic offline export with deterministic timing
- [ ] **EDIT-18** [P3] Add procedural world authoring graphs
- [ ] **EDIT-19** [P3] Add editor extension and plugin SDK
- [ ] **EDIT-20** [P3] Add collaborative editing with conflict resolution

## 29. Future platform and deployment (PORT)

- [ ] **PORT-1** [P1] Establish headless CI software rendering fallback
- [ ] **PORT-2** [P1] Define minimum supported GPU feature levels
- [ ] **PORT-3** [P1] Add explicit capability matrix for each backend
- [ ] **PORT-4** [P1] Add automated shader fallback verification
- [ ] **PORT-5** [P2] Qualify native Linux Vulkan builds
- [ ] **PORT-6** [P2] Add Linux windowing and input integration
- [ ] **PORT-7** [P2] Qualify macOS strategy through a documented backend or translation layer
- [ ] **PORT-8** [P2] Qualify ARM64 builds and architecture-specific optimizations
- [ ] **PORT-9** [P2] Add Android Vulkan capability tiers and thermal budgets
- [ ] **PORT-10** [P2] Evaluate iOS deployment feasibility and backend requirements
- [ ] **PORT-11** [P2] Improve WebGPU feature negotiation and browser memory behavior
- [ ] **PORT-12** [P2] Add portable file system and path handling tests
- [ ] **PORT-13** [P2] Add high-DPI and multi-monitor support
- [ ] **PORT-14** [P2] Add controller and accessibility testing across platforms
- [ ] **PORT-15** [P3] Evaluate OpenXR and stereo rendering
- [ ] **PORT-16** [P3] Add VR latency and comfort validation
- [ ] **PORT-17** [P3] Explore AR integration with platform-native tracking
- [ ] **PORT-18** [P3] Investigate handheld performance presets
- [ ] **PORT-19** [P3] Evaluate console support subject to platform access and licensing

## 30. Reliability, engineering governance and release expansion (OPS)

- [ ] **OPS-1** [P0] Add machine-readable roadmap status and evidence links
- [ ] **OPS-2** [P0] Establish baseline snapshots without resetting existing changes
- [ ] **OPS-3** [P1] Add clean-build and incremental-build timing reports
- [ ] **OPS-4** [P1] Add sanitizers and static analysis on supported toolchains
- [ ] **OPS-5** [P1] Add fuzzing for asset, scene and shader parsers
- [ ] **OPS-6** [P1] Add dependency lockfiles and supply-chain inventory
- [ ] **OPS-7** [P1] Add automated third-party license notices
- [ ] **OPS-8** [P1] Add resource lifetime stress and resize/teardown loops
- [ ] **OPS-9** [P1] Add device-loss and allocation-failure injection tests
- [ ] **OPS-10** [P1] Add long-running thermal-stable soak tests
- [ ] **OPS-11** [P1] Add deterministic random seeds and repeatable capture manifests
- [ ] **OPS-12** [P1] Add failure artifact retention and bisect-friendly test metadata
- [ ] **OPS-13** [P1] Add CI timeout handling and flaky-test quarantine policy
- [ ] **OPS-14** [P1] Add performance baselines keyed by adapter, driver and scene
- [ ] **OPS-15** [P1] Add regression dashboards and release acceptance scorecards
- [ ] **OPS-16** [P1] Add documented contributor code review and testing rules
- [ ] **OPS-17** [P2] Add API compatibility and deprecation policy
- [ ] **OPS-18** [P2] Add signed reproducible release artifacts
- [ ] **OPS-19** [P2] Add secure update and package verification workflow
- [ ] **OPS-20** [P2] Add plugin sandbox and permission model research
- [ ] **OPS-21** [P2] Add crash reports with opt-in privacy controls
- [ ] **OPS-22** [P2] Add documentation versioning and API reference generation
- [ ] **OPS-23** [P2] Add issue templates, security disclosure and contribution guidelines
- [ ] **OPS-24** [P3] Add long-term support release policy
- [ ] **OPS-25** [P3] Add compatibility certification for external projects

## 31. AI-assisted development and scene diagnostics (AI)

- [ ] **AI-1** [P1] Create explicit scene tool schemas and capability discovery
- [ ] **AI-2** [P1] Add safe transactional scene edits with rollback
- [ ] **AI-3** [P1] Add dry-run previews and change manifests
- [ ] **AI-4** [P1] Add geometry-aware screenshot camera planning
- [ ] **AI-5** [P1] Add automatic close-up selection for suspicious regions
- [ ] **AI-6** [P1] Add semantic object labels and searchable scene inventory
- [ ] **AI-7** [P1] Add calibrated image comparison using stable reference captures
- [ ] **AI-8** [P1] Add scene constraints for circulation and collision clearance
- [ ] **AI-9** [P1] Add repeatable multi-angle defect reports
- [ ] **AI-10** [P1] Add offline batch asset validation and repair proposals
- [ ] **AI-11** [P2] Add asset placement optimization under semantic constraints
- [ ] **AI-12** [P2] Add procedural layout generation with independently verified navigation
- [ ] **AI-13** [P2] Add screenshot annotation and defect-to-object mapping
- [ ] **AI-14** [P2] Add automatic benchmark experiment planning with thermal limits
- [ ] **AI-15** [P2] Add tool-level permission and destructive-action confirmation
- [ ] **AI-16** [P2] Add versioned tool contracts and compatibility tests
- [ ] **AI-17** [P2] Add reproducible agent handoff summaries with evidence links
- [ ] **AI-18** [P3] Add opt-in natural-language editor commands
- [ ] **AI-19** [P3] Add AI-assisted material parameter fitting against reference images
- [ ] **AI-20** [P3] Add procedural level generation with playability gates

## 32. Showcases, benchmarks and acceptance (DEMO)

- [ ] **DEMO-1** [P1] Build isolated reference scenes for GI, shadows and transparency
- [ ] **DEMO-2** [P1] Build a material stress-test scene with known physical parameters
- [ ] **DEMO-3** [P1] Build a motion-vector and temporal history test course
- [ ] **DEMO-4** [P1] Build a GPU streaming stress scene with unique assets
- [ ] **DEMO-5** [P1] Build a foliage and alpha-test benchmark
- [ ] **DEMO-6** [P1] Build a dense moving-cloud camera path benchmark
- [ ] **DEMO-7** [P1] Build an indoor/outdoor exposure transition benchmark
- [ ] **DEMO-8** [P1] Build repeatable Station 04 walk-through and collision checks
- [ ] **DEMO-9** [P1] Create native-resolution comparison contact sheets
- [ ] **DEMO-10** [P1] Define screenshot defect severity and release blocking thresholds
- [ ] **DEMO-11** [P2] Build a large open-world gameplay demonstration
- [ ] **DEMO-12** [P2] Build an animated character and physics demonstration
- [ ] **DEMO-13** [P2] Build a water and weather demonstration
- [ ] **DEMO-14** [P2] Build a city and night-lighting demonstration
- [ ] **DEMO-15** [P2] Build low-end and high-end graphics preset comparisons
- [ ] **DEMO-16** [P2] Publish reproducible benchmark specifications and capture metadata
- [ ] **DEMO-17** [P2] Create matched Unreal comparison protocol without unsupported superiority claims
- [ ] **DEMO-18** [P3] Build a complete small playable reference game
- [ ] **DEMO-19** [P3] Establish community benchmark submission and validation format
- [ ] **DEMO-20** [P3] Add long-term scene compatibility fixtures

# Creative toolchain expansion

Black Cinema is the approved name of the cinematic sequencer and timeline system. Its evaluation runtime should be usable headlessly, in games, by BlackBridge and by the future Black Studio editor. The other new sections define capabilities rather than new product names.

The code-first modeling SDK must be useful without opening a GUI: a short script or a validated declarative asset specification should generate, place, inspect, revise and export a real model. AI integrations must operate through typed, versioned interfaces with permission boundaries, rather than relying on arbitrary editor clicks or unrestricted execution of model-generated code.

2D game development and 2D animation are distinct first-class workflows, sharing scene, asset, animation and cinematic foundations with 3D where practical. The 2D renderer must not require the costly 3D lighting pipeline for ordinary sprites.

## 33. Black Cinema — cinematic sequencer and timeline (CINE)

- [ ] **CINE-1** [P1] Define a versioned sequence asset format with stable object bindings and track IDs
- [ ] **CINE-2** [P1] Implement a deterministic sequence evaluation runtime independent of editor UI
- [ ] **CINE-3** [P1] Implement timeline transport: play, pause, stop, scrub, step, loop and playback ranges
- [ ] **CINE-4** [P1] Implement rational frame rates, subframe evaluation and timecode conversion
- [ ] **CINE-5** [P1] Implement transform tracks for position, rotation and scale
- [ ] **CINE-6** [P1] Implement scalar, vector, color, boolean and enum property tracks
- [ ] **CINE-7** [P1] Implement keyframe creation, deletion, duplication and snapping
- [ ] **CINE-8** [P1] Implement step, linear, cubic Hermite and Bezier curve interpolation
- [ ] **CINE-9** [P1] Implement quaternion shortest-path rotation interpolation and rotation continuity
- [ ] **CINE-10** [P1] Implement curve tangent editing, easing, weighted handles and curve extrapolation
- [ ] **CINE-11** [P1] Implement sequence object binding, rebinding, spawnable objects and persistent objects
- [ ] **CINE-12** [P1] Implement track and section blending, weights, overlap rules and additive layers
- [ ] **CINE-13** [P1] Implement event tracks with deterministic seek and replay semantics
- [ ] **CINE-14** [P1] Implement camera tracks and camera cut tracks
- [ ] **CINE-15** [P1] Implement camera lens controls: focal length, aperture, focus distance and sensor size
- [ ] **CINE-16** [P1] Implement camera rigs, dolly paths, look-at targets and smooth camera motion
- [ ] **CINE-17** [P1] Implement visibility, material parameter, light, atmosphere and weather tracks
- [ ] **CINE-18** [P1] Implement animation clip tracks with trim, speed, loop, reverse and blend controls
- [ ] **CINE-19** [P1] Implement audio tracks with waveform previews, fades, sync and markers
- [ ] **CINE-20** [P1] Implement marker, bookmark, chapter and shot metadata
- [ ] **CINE-21** [P1] Implement undoable timeline commands and validated batch editing
- [ ] **CINE-22** [P1] Expose sequence authoring, keyframes and playback through BlackBridge and script APIs
- [ ] **CINE-23** [P1] Implement frame-accurate offline image sequence rendering with fixed simulation time
- [ ] **CINE-24** [P1] Implement resumable render jobs, per-shot manifests and render output validation
- [ ] **CINE-25** [P2] Implement Black Studio timeline panel with track hierarchy, selection and curve editor
- [ ] **CINE-26** [P2] Implement nested sequences, reusable shots, subsequences and master sequences
- [ ] **CINE-27** [P2] Implement shot takes, alternative camera angles and versioned shot review
- [ ] **CINE-28** [P2] Implement animation recording from live gameplay and simulation
- [ ] **CINE-29** [P2] Implement constraint baking and simulation bake tracks
- [ ] **CINE-30** [P2] Implement timeline-triggered particles, physics, decals and procedural generators
- [ ] **CINE-31** [P2] Implement subtitle and caption tracks with localization
- [ ] **CINE-32** [P2] Implement 2D/3D mixed compositing, overlays, fades and letterboxing
- [ ] **CINE-33** [P2] Implement configurable multi-pass cinematic exports: beauty, depth, normals, IDs and motion
- [ ] **CINE-34** [P2] Implement EXR and PNG sequences, optional FFmpeg video/audio muxing and color metadata
- [ ] **CINE-35** [P2] Implement motion-blur shutter sampling, temporal warmup and render-quality overrides
- [ ] **CINE-36** [P2] Implement sequence templates for character scenes, product shots and flythroughs
- [ ] **CINE-37** [P2] Implement cinematic scene validation for clipping, focus, camera clearance and missing assets
- [ ] **CINE-38** [P2] Build a Black Cinema demo with multiple shots, synchronized audio and animated characters
- [ ] **CINE-39** [P3] Investigate non-linear editorial interchange and interchange with external animation tools
- [ ] **CINE-40** [P3] Add collaborative shot review, comments and version comparison
- [ ] **CINE-41** [P3] Investigate virtual production, live camera control and motion capture recording

## 34. Animation runtime, rigging and character tools (ANIM)

- [ ] **ANIM-1** [P1] Define skeleton, joint hierarchy, bind pose and animation clip contracts
- [ ] **ANIM-2** [P1] Implement robust skeletal animation asset import and validation
- [ ] **ANIM-3** [P1] Implement CPU reference skinning and GPU skinning with matching numerical tests
- [ ] **ANIM-4** [P1] Implement joint transform evaluation and parent-child propagation
- [ ] **ANIM-5** [P1] Implement animation sampling, keyframe interpolation and clip looping
- [ ] **ANIM-6** [P1] Implement animation playback speed, pause, seek and fixed-timestep behavior
- [ ] **ANIM-7** [P1] Implement animation blending, crossfades and additive layers
- [ ] **ANIM-8** [P1] Implement animation masks for upper body, lower body and individual joints
- [ ] **ANIM-9** [P1] Implement root motion extraction and application
- [ ] **ANIM-10** [P1] Implement animated bounds and skinned mesh culling
- [ ] **ANIM-11** [P1] Integrate skinned geometry with shadows, motion vectors and reflection policies
- [ ] **ANIM-12** [P1] Expose rig, bone and animation controls through code and BlackBridge
- [ ] **ANIM-13** [P2] Implement animation state machines and transition rules
- [ ] **ANIM-14** [P2] Implement blend trees and directional locomotion blend spaces
- [ ] **ANIM-15** [P2] Implement IK solvers: two-bone, CCD and FABRIK
- [ ] **ANIM-16** [P2] Implement joint limits, look-at, aim, parent and distance constraints
- [ ] **ANIM-17** [P2] Implement FK/IK switching and constraint blending
- [ ] **ANIM-18** [P2] Implement foot placement, ground alignment and motion warping
- [ ] **ANIM-19** [P2] Implement skeleton retargeting and humanoid mapping
- [ ] **ANIM-20** [P2] Implement morph targets, blend shapes and facial expressions
- [ ] **ANIM-21** [P2] Implement viseme tracks, audio-driven lip sync input and expression blending
- [ ] **ANIM-22** [P2] Implement procedural breathing, gaze, blink and secondary motion
- [ ] **ANIM-23** [P2] Implement runtime rig controls and reusable pose libraries
- [ ] **ANIM-24** [P2] Implement animation events, notifies and gameplay synchronization
- [ ] **ANIM-25** [P2] Implement animation compression, error bounds and streaming
- [ ] **ANIM-26** [P2] Implement ragdoll-to-animation blending and physics-driven joints
- [ ] **ANIM-27** [P2] Implement animation debug visualizations and joint inspector tools
- [ ] **ANIM-28** [P2] Implement pose export, baking and interchange with external tools
- [ ] **ANIM-29** [P2] Build animated furniture, machinery, doors and solar panel demonstrations
- [ ] **ANIM-30** [P2] Build a character locomotion and facial animation qualification scene
- [ ] **ANIM-31** [P3] Investigate motion matching and learned motion synthesis with deterministic fallback
- [ ] **ANIM-32** [P3] Investigate motion capture retargeting and markerless pose input
- [ ] **ANIM-33** [P3] Implement cloth, hair and accessory secondary animation where feasible

## 35. Code-first procedural 3D modeling and geometry generation (PROC)

- [ ] **PROC-1** [P1] Define a stable procedural geometry API shared by C++ and Python tooling
- [ ] **PROC-2** [P1] Provide a standalone headless Python modeling SDK with concise examples
- [ ] **PROC-3** [P1] Provide a compact declarative JSON scene and geometry format with schema validation
- [ ] **PROC-4** [P1] Define consistent coordinates, units, winding, normals, UVs and tangent conventions
- [ ] **PROC-5** [P1] Implement parameterized primitive builders: box, sphere, cylinder, cone, capsule, plane and torus
- [ ] **PROC-6** [P1] Implement rounded boxes, bevels, chamfers, fillets and inset faces
- [ ] **PROC-7** [P1] Implement polyline, spline and Bezier curve builders
- [ ] **PROC-8** [P1] Implement profile extrusion, sweep, loft, lathe and tube-along-path operations
- [ ] **PROC-9** [P1] Implement reusable transforms, pivots, alignment and local coordinate frames
- [ ] **PROC-10** [P1] Implement mesh merge, weld, split and material assignment operations
- [ ] **PROC-11** [P1] Implement UV generation for planar, box, cylindrical and spherical projections
- [ ] **PROC-12** [P1] Implement automatic smooth and flat normals, tangent generation and hard-edge controls
- [ ] **PROC-13** [P1] Implement material slots and PBR parameter builders with texture binding
- [ ] **PROC-14** [P1] Implement deterministic random seeds, parameter ranges and generation manifests
- [ ] **PROC-15** [P1] Implement named object parts, semantic anchors and attachment points
- [ ] **PROC-16** [P1] Implement dimension-aware snapping and placement against floors, walls and surfaces
- [ ] **PROC-17** [P1] Implement bounding-box, oriented-box and mesh intersection queries
- [ ] **PROC-18** [P1] Implement support-contact, minimum clearance and containment constraints
- [ ] **PROC-19** [P1] Implement procedural scene graph hierarchies, reusable components and instancing
- [ ] **PROC-20** [P1] Implement safe GLB/glTF export and round-trip import validation
- [ ] **PROC-21** [P1] Implement automatic degenerate triangle, bad winding, nonfinite and index-range validation
- [ ] **PROC-22** [P1] Implement non-manifold, hole, self-intersection and duplicate surface diagnostics
- [ ] **PROC-23** [P1] Implement texture aspect ratio and texel-density diagnostics
- [ ] **PROC-24** [P1] Implement automated camera framing and multi-angle preview renders for generated meshes
- [ ] **PROC-25** [P1] Implement geometry metrics: triangles, vertices, material batches, bounds, estimated memory
- [ ] **PROC-26** [P1] Implement a procedural asset test harness with golden images and numeric contracts
- [ ] **PROC-27** [P1] Implement parameter edits and regeneration without replacing unrelated scene geometry
- [ ] **PROC-28** [P1] Implement transaction-based asset writes, backups, dry runs and rollback
- [ ] **PROC-29** [P1] Expose generation, preview, inspection and repair through BlackBridge tool contracts
- [ ] **PROC-30** [P1] Build a reusable examples library for furniture, industrial equipment, plants and architecture
- [ ] **PROC-31** [P2] Implement robust CSG union, difference and intersection with explicit failure reporting
- [ ] **PROC-32** [P2] Implement polygon triangulation, holes, clipping and extruded text
- [ ] **PROC-33** [P2] Implement constrained surface tessellation and mesh simplification
- [ ] **PROC-34** [P2] Implement procedural LOD generation and Black Mesh cluster/page preparation
- [ ] **PROC-35** [P2] Implement procedural normal, roughness, AO and material detail texture baking
- [ ] **PROC-36** [P2] Implement spline cables, pipes, ducts, connectors, fasteners and modular walls
- [ ] **PROC-37** [P2] Implement procedural stairs, railings, windows, doors and room layouts
- [ ] **PROC-38** [P2] Implement botanical branching, leaf variation and vegetation LODs
- [ ] **PROC-39** [P2] Implement parametric furniture with articulated parts and animation-ready pivots
- [ ] **PROC-40** [P2] Implement shape grammars, reusable generator graphs and parameter presets
- [ ] **PROC-41** [P2] Implement generator dependency graphs and incremental rebuild caching
- [ ] **PROC-42** [P2] Implement live preview, parameter inspector and generator graph integration in Black Studio
- [ ] **PROC-43** [P2] Implement procedural scene assembly with collision-aware placement and path clearance
- [ ] **PROC-44** [P2] Implement automatic asset repair suggestions with before/after validation
- [ ] **PROC-45** [P2] Build an end-to-end code-generated showcase without manual mesh editing
- [ ] **PROC-46** [P3] Investigate signed-distance-field modeling and implicit surface extraction
- [ ] **PROC-47** [P3] Investigate differentiable shape fitting against authorized reference images
- [ ] **PROC-48** [P3] Investigate CAD/B-rep import and parametric solid interchange
- [ ] **PROC-49** [P3] Investigate procedural terrain and city generation with runtime streaming

## 36. AI model integration, generators and engine control (AIM)

- [ ] **AIM-1** [P1] Define a model-neutral tool protocol for local and external AI agents
- [ ] **AIM-2** [P1] Expose versioned machine-readable capabilities, input schemas and structured errors
- [ ] **AIM-3** [P1] Expose scene inventory, stable object IDs, hierarchy, transforms and asset metadata
- [ ] **AIM-4** [P1] Expose selection, spatial queries, mesh statistics and object bounding volumes
- [ ] **AIM-5** [P1] Expose pixel picking, world-position reconstruction and object-ID lookup
- [ ] **AIM-6** [P1] Expose camera creation, movement, framing and multi-angle capture
- [ ] **AIM-7** [P1] Expose depth, normals, albedo, roughness, material IDs, motion and lighting debug buffers
- [ ] **AIM-8** [P1] Expose controlled scene mutations and reversible batch transactions
- [ ] **AIM-9** [P1] Expose procedural geometry SDK operations and asset previews
- [ ] **AIM-10** [P1] Expose Black Cinema timeline, track and keyframe editing operations
- [ ] **AIM-11** [P1] Expose animation clips, skeletons, poses and rig controls
- [ ] **AIM-12** [P1] Expose 2D scene, sprite, tilemap and animation editing operations
- [ ] **AIM-13** [P1] Expose renderer settings, GPU timing, resource usage and validation results
- [ ] **AIM-14** [P1] Implement schema-validated plans, dry runs, diff previews and explicit apply operations
- [ ] **AIM-15** [P1] Implement idempotent request IDs, cancellation, progress and bounded execution
- [ ] **AIM-16** [P1] Implement versioned snapshots, artifact hashes and reproducible job manifests
- [ ] **AIM-17** [P1] Implement permission scopes for read-only inspection, asset generation and scene editing
- [ ] **AIM-18** [P1] Implement confirmation for destructive, expensive, external or publishing actions
- [ ] **AIM-19** [P1] Implement safe workspace boundaries and isolate untrusted scripts, assets and model outputs
- [ ] **AIM-20** [P1] Implement limits on generation size, execution time, VRAM and disk use
- [ ] **AIM-21** [P1] Implement audit logs and human-readable edit summaries without storing secrets
- [ ] **AIM-22** [P1] Implement model adapters with configurable local endpoints and optional external providers
- [ ] **AIM-23** [P1] Implement generator adapter interfaces for text-to-image, image-to-image, texture and mesh generation
- [ ] **AIM-24** [P1] Implement generator adapters for animation, voice, audio and music with appropriate rights checks
- [ ] **AIM-25** [P1] Implement typed artifact import with metadata, provenance and license tracking
- [ ] **AIM-26** [P1] Implement generated asset quarantine, validation and explicit scene promotion
- [ ] **AIM-27** [P1] Implement preview-first workflows for images, generated models and material maps
- [ ] **AIM-28** [P1] Implement automatic checks for overlapping meshes, stretched textures and invalid topology
- [ ] **AIM-29** [P1] Implement reproducible AI agent task handoffs with snapshots and acceptance criteria
- [ ] **AIM-30** [P1] Build a model-independent agent integration test suite with mocked providers
- [ ] **AIM-31** [P2] Implement asynchronous in-engine job queue with cancellation and visible status
- [ ] **AIM-32** [P2] Implement local model inference integration with GPU memory arbitration
- [ ] **AIM-33** [P2] Implement configurable model profiles, capability discovery and fallback adapters
- [ ] **AIM-34** [P2] Implement reference-conditioned generation using explicitly supplied assets
- [ ] **AIM-35** [P2] Implement AI-assisted texture-to-PBR channel estimation with physical validation
- [ ] **AIM-36** [P2] Implement AI-generated mesh retopology and LOD workflow with quality gates
- [ ] **AIM-37** [P2] Implement text-to-animation and pose-to-animation adapter workflows
- [ ] **AIM-38** [P2] Implement AI-assisted cinematic shot planning and camera paths with clearance constraints
- [ ] **AIM-39** [P2] Implement model-generated dialogue, subtitles and lip-sync timeline integration
- [ ] **AIM-40** [P2] Implement natural-language scene editing through approved structured commands
- [ ] **AIM-41** [P2] Implement agent-controlled in-editor preview sessions and feedback loops
- [ ] **AIM-42** [P2] Implement multi-agent task coordination with ownership and conflict detection
- [ ] **AIM-43** [P2] Implement opt-in generated NPC dialogue with latency budgets and offline fallback
- [ ] **AIM-44** [P2] Build an end-to-end agent demo: generate, place, animate, light, inspect and revise an asset
- [ ] **AIM-45** [P3] Investigate learned procedural modeling tools and reference-guided generation
- [ ] **AIM-46** [P3] Investigate embodied scene agents for simulation and gameplay testing
- [ ] **AIM-47** [P3] Investigate local on-device creative model optimization under explicit resource budgets

## 37. 2D game engine and hybrid 2D/3D rendering (D2)

- [ ] **D2-1** [P1] Define 2D world coordinates, pixels-per-unit, layering and camera conventions
- [ ] **D2-2** [P1] Implement orthographic cameras, viewport scaling and pixel-perfect rendering
- [ ] **D2-3** [P1] Implement efficient sprite rendering with tint, flip, pivots and UV regions
- [ ] **D2-4** [P1] Implement sprite batching, texture atlases and instancing
- [ ] **D2-5** [P1] Implement 2D transform hierarchies and scene composition
- [ ] **D2-6** [P1] Implement deterministic sorting layers, order-in-layer and transparency rules
- [ ] **D2-7** [P1] Implement sprite import, sprite sheet slicing and atlas metadata
- [ ] **D2-8** [P1] Implement nearest-neighbor and filtered sampling policies for pixel art and HD sprites
- [ ] **D2-9** [P1] Implement render-target scaling, integer scaling and letterboxing
- [ ] **D2-10** [P1] Implement 2D scene serialization and asset references
- [ ] **D2-11** [P1] Implement 2D input mapping, pointer picking and screen-to-world conversion
- [ ] **D2-12** [P1] Implement 2D collision shapes: rectangle, circle, capsule and polygon
- [ ] **D2-13** [P1] Implement 2D collision layers, overlap queries and trigger events
- [ ] **D2-14** [P1] Implement 2D rigid-body integration with fixed-timestep simulation
- [ ] **D2-15** [P1] Implement 2D character movement, slopes, platforms and one-way collisions
- [ ] **D2-16** [P1] Implement tilemap assets, tile layers and grid coordinates
- [ ] **D2-17** [P1] Implement tilemap collision generation and batched rendering
- [ ] **D2-18** [P1] Implement reusable tile palettes and tile placement via code
- [ ] **D2-19** [P1] Implement parallax backgrounds and multi-layer scrolling
- [ ] **D2-20** [P1] Implement text and UI rendering with font atlases and layout controls
- [ ] **D2-21** [P1] Implement 2D particles, trails and simple effects
- [ ] **D2-22** [P1] Implement 2D debug drawing, collision outlines and camera bounds
- [ ] **D2-23** [P1] Implement headless 2D testing and deterministic screenshot fixtures
- [ ] **D2-24** [P1] Expose 2D game creation, scene editing and sprite control through code and BlackBridge
- [ ] **D2-25** [P2] Implement 2D editor viewport, tilemap painting and sprite selection
- [ ] **D2-26** [P2] Implement autotiling, terrain brushes and procedural map generation
- [ ] **D2-27** [P2] Implement 2D skeletal and mesh-deformed sprite rendering
- [ ] **D2-28** [P2] Implement normal-mapped sprites, 2D lights and 2D shadow casters
- [ ] **D2-29** [P2] Implement 2D post-processing, outlines, masks, clipping and distortion shaders
- [ ] **D2-30** [P2] Implement vector shape drawing and signed-distance-field UI
- [ ] **D2-31** [P2] Implement navigation grids and 2D pathfinding
- [ ] **D2-32** [P2] Implement touch, controller and desktop input support
- [ ] **D2-33** [P2] Implement 2D audio positioning and interactive sound triggers
- [ ] **D2-34** [P2] Implement 2D camera smoothing, bounds, shake and follow targets
- [ ] **D2-35** [P2] Implement 2.5D rendering with sprites in 3D scenes and depth-aware composition
- [ ] **D2-36** [P2] Implement 2D UI overlays inside 3D games and Black Cinema sequences
- [ ] **D2-37** [P2] Build playable platformer, top-down and pixel-art reference games
- [ ] **D2-38** [P2] Qualify 2D runtime across native and supported web/mobile backends
- [ ] **D2-39** [P3] Investigate high-volume 2D simulations and GPU-driven sprite worlds

## 38. 2D animation, motion graphics and hybrid cinematics (A2)

- [ ] **A2-1** [P1] Define sprite animation clip assets with frame durations and loop rules
- [ ] **A2-2** [P1] Implement frame-by-frame sprite playback with deterministic timing
- [ ] **A2-3** [P1] Implement sprite animation states, transitions and playback events
- [ ] **A2-4** [P1] Implement sprite sheet generation and trimming with stable pivots
- [ ] **A2-5** [P1] Implement keyframed 2D position, rotation, scale, color and opacity
- [ ] **A2-6** [P1] Implement easing functions, curves and motion paths
- [ ] **A2-7** [P1] Implement 2D hierarchical cutout rigs with pivot-based joints
- [ ] **A2-8** [P1] Implement 2D skeletal weights, mesh deformation and inverse kinematics
- [ ] **A2-9** [P1] Implement 2D animation layers, additive motion and blend controls
- [ ] **A2-10** [P1] Implement frame, bone and expression tracks in Black Cinema
- [ ] **A2-11** [P1] Implement synchronized audio and 2D lip-sync viseme tracks
- [ ] **A2-12** [P1] Implement reusable facial expression sets, blinks and eye tracking inputs
- [ ] **A2-13** [P1] Implement 2D scene preview, camera framing and timeline scrubbing
- [ ] **A2-14** [P1] Implement compositing of sprites, vector shapes, text and overlays
- [ ] **A2-15** [P1] Implement 2D mask, matte, clipping and layer blending controls
- [ ] **A2-16** [P1] Implement animated text, titles, credits and kinetic typography
- [ ] **A2-17** [P1] Expose frame, layer, rig and keyframe generation via code and AI tool APIs
- [ ] **A2-18** [P1] Implement deterministic render export for transparent PNG sequences
- [ ] **A2-19** [P2] Implement onion-skin views and frame drawing/import workflows
- [ ] **A2-20** [P2] Implement 2D dope sheet, curve editor and animation workspace in Black Studio
- [ ] **A2-21** [P2] Implement reusable motion graphics templates and transitions
- [ ] **A2-22** [P2] Implement vector path animation and shape morphing
- [ ] **A2-23** [P2] Implement procedural 2D asset generation from curves and geometry primitives
- [ ] **A2-24** [P2] Implement particle-driven motion graphics and audio-reactive parameter tracks
- [ ] **A2-25** [P2] Implement layered character rigs with facial deformation and mouth shapes
- [ ] **A2-26** [P2] Implement 2D/3D mixed scenes with proper camera and compositing controls
- [ ] **A2-27** [P2] Implement animated GIF and video export through optional encoding tools
- [ ] **A2-28** [P2] Implement 2D character animation and motion graphics benchmark fixtures
- [ ] **A2-29** [P2] Build a short animated film using Black Cinema with both 2D and 3D elements
- [ ] **A2-30** [P3] Investigate import and interchange with external 2D animation formats
- [ ] **A2-31** [P3] Investigate reference-driven 2D pose generation with constrained rig output

## Creative toolchain dependency and acceptance plan

Existing IDs remain valid. CORE animation tasks, STUDIO timeline tasks, EDIT sequencer tasks, ASSET import tasks, and LAB/AI automation tasks are parent milestones or integration points for these more granular tasks; do not count overlapping implementation twice. Black Cinema runtime development may proceed before the full Black Studio UI, which remains deferred. No new subsystem is represented as already implemented.

| Milestone | Dependencies and measurable acceptance |
|---|---|
| Code-first procedural modeling | PROC-1 through PROC-30: generate a parameterized desk, industrial cabinet and potted plant from short scripts; validate units, topology, UVs and placement; export GLB and inspect actual rendered views. |
| Black Cinema runtime | CINE-1 through CINE-23: create a camera cut sequence with animated objects and lights using only code; seek and render the same frame repeatedly with deterministic state and aligned audio timing. |
| Animation runtime | ANIM-1 through ANIM-12: import a skeleton and animation clip, validate CPU/GPU skinning and demonstrate correct playback and shadow integration. Expand rigging and character features after this foundation. |
| AI integration | AIM-1 through AIM-29: an authorized model can query scene state, propose and preview a change, generate a validated asset, apply an approved transaction, inspect the render and undo its edit. Test with mocked providers before connecting external services. |
| 2D game foundation | D2-1 through D2-24: render sprites, animate characters, load tilemaps, resolve collisions and run a small playable scene using a lightweight render path; verify pixel-perfect capture and fixed-timestep behavior. |
| 2D animation foundation | A2-1 through A2-18: create a short animated 2D character sequence with audio synchronization, layered poses, expressions and transparent frame export; verify deterministic playback and timeline seeking. |
| Integrated showcase | Build a short Black Cinema film that combines procedural 3D props, animated characters, 2D graphics and AI-assisted scene editing. Preserve all sources, rendering settings and permissions. |

### Recommended order for creative systems

1. PROC and AIM foundations: stable geometry schemas, safe transactions, structured inspection and actual preview renders. Connect to existing LAB/AI contracts.
2. CINE and ANIM runtime: deterministic timeline evaluation, transform/property animation, camera cuts and skeletal playback, with headless authoring before GUI work.
3. D2 and A2: lightweight sprite/tile rendering, 2D physics and animation integrated with Black Cinema.
4. Higher-level generators and local model adapters: validate generated assets before importing, respect resource budgets and require approval for external or destructive actions.
5. Black Studio authoring panels, advanced animation tools, offline rendering and the integrated creative showcase.

## Original quick-start packages

- Make Station 04 look AAA: ENV + MAT.
- Fix all visible rendering bugs: ENV-1, ENV-2, ENV-7, GI-1, GI-7, SHD-4, SHD-5, SHD-6, BU-6, BU-7.
- Road to 120 FPS: RHI-1, RHI-2, GI-2, GI-3, GI-4, REF-1, REF-2 and PERF.
- Build the next-generation renderer: GI + REF + SHD + BU + RHI.
- Finish planetary rendering: ATM + CLOUD + FOG + WORLD.

## New creative quick-start packages

- Build the code-first model workshop: PROC-1 through PROC-30, AIM-1 through AIM-8, AIM-13 through AIM-20.
- Build Black Cinema foundations: CINE-1 through CINE-23, ANIM-1 through ANIM-12, AIM-9.
- Build 2D games: D2-1 through D2-24, A2-1 through A2-6.
- Build 2D animation and cinematic tools: A2-1 through A2-18, CINE-1 through CINE-23, AIM-11.
- Build AI creative integration: AIM, PROC and the existing LAB/AI work, staged by permission and capability dependencies.

## Next selected batch

The preceding selector had LAB-1 through LAB-13 selected. Recorded for continuity, not authorization to begin implementation in this save-only turn.

## Source records

- [Master plan](MASTER_PLAN.md)
- [Optimization roadmap](BLACK_ENGINE_OPTIMIZATION_ROADMAP.md)
- [Black Horizon v1 roadmap](BLACK_HORIZON_V1_ROADMAP.md)
- [Current status](CURRENT_STATUS.md)
- [Active next work](NEXT.md)
- [Known failures](KNOWN_FAILURES.md)
- [Production readiness campaign](BLACK_ENGINE_PR005_PRODUCTION_READINESS.md)
- [Latest scene repair evidence](BLACK_HORIZON_QUALITY_V31_SCENE_REPAIR.md)

## Change log

- 2026-12-01: Consolidated original 291 tasks; added 215 future tasks. No engine code changed.
- 2026-12-01: Added Black Cinema and five connected creative systems; 240 additional tasks. Original 506 task rows preserved. Roadmap only; no engine code changed.
- 2026-12-01: Initial source-linked feasibility review and test-design coverage for 91 selected research/documentation/benchmark candidates; eight independent CPU experiments passed. See [coverage registry](../research/RESEARCH_COVERAGE_2026-12-01.md). No task checkbox promoted solely on review.
- 2026-12-01: Second research wave: deeper radiance transport, 2D vector/sprite rendering, animation and generative-model review; six additional CPU reference suites passed. See [integration and readiness](BLACK_ENGINE_RESEARCH_INTEGRATION_2026-12-01.md). Task IDs, priorities and completion status unchanged.
- 2026-12-01: Renderer Foundations v1: partial RHI-1/2/7/9 and PERF-2 implemented and tested; native Vulkan two-color G-buffer proof, sampled resolve, per-pass graph timing, barrier spans and bounded transient plane allocation. 1080p Station 04 pixel-exact to prior binary; 144 measured 720p frames. See [verified checkpoint](BLACK_ENGINE_RENDERER_FOUNDATIONS_V1.md). Full deferred renderer and D3D12 MRT not yet complete.
- 2026-12-01: Renderer Foundations v2: real Station 04 material G-buffer and separate diagnostic resolve, 117 opaque draws / 2.64M source triangles, full-plane CPU/forward parity within one 8-bit channel level at 720p/1080p. Optional mip-chain mode qualified; RHI-1/2 remain partial pending production PBR integration. See [verified checkpoint](BLACK_ENGINE_RENDERER_FOUNDATIONS_V2.md).
- 2026-12-01: Renderer Foundations v3: native Vulkan HDR direct GGX lighting, world-position reconstruction and 16 scene point lights; 720p/1080p captures and 200,000 CPU BRDF samples. See [verified checkpoint](BLACK_ENGINE_RENDERER_FOUNDATIONS_V3.md). Standalone prototype; production deferred integration, clustered lights, shadows and GI remain open.
