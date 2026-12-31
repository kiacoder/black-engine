# Black Engine — product constitution and master plan

**Project history:** [Founding dates, development phases and evidence](BLACK_ENGINE_HISTORY.md) · [288-commit historical ledger](BLACK_ENGINE_COMMIT_LEDGER_2026-12-22.md).

## Current playable sky decision (2026-12-20)

Use the approved single cumulus family in the game and mountain-base demo. Keep future editor support data-driven and separate from shipping the UI. Preserve native atmosphere and weather research paths; this is a bounded backdrop, not a lighting or volume replacement.

[Project Horizon cumulus guide](PROJECT_HORIZON_CUMULUS_SKY.md)

## Historical checkpoint — 2026-11-29

Current user direction: build Project Horizon and rendering technology together, editor later; preserve visual quality while optimizing. 120 FPS at native 1080p is a qualification target. [Current status](CURRENT_STATUS.md) · [Next work](NEXT.md) · [Demo evidence](PROJECT_HORIZON_FINDINGS.md). Historical scope decisions remain intact.

---

## Historical material (retained; not current status)

**2026-11-23 architecture decision:** Black-Horizon fog/cloud must be modular, with multiple independent Scene layers and replaceable FogModel, CloudDensityProvider, CloudLightingProvider and HDR FrameGraph composition. This is [approved design](BLACK_HORIZON_MODULAR_WEATHER_ARCHITECTURE.md), **not implementation of all weather types** or a new Black-Mesh version. The latest H3.6A.1 visual prototype was rejected; the next stage is design/research, not new noise thresholds. [Current status](CURRENT_STATUS.md) / [NEXT](NEXT.md).

**2026-11-21 scope amendment:** Horizon One is now active, not merely a hypothetical year-2 project. Its authoritative v1 scope is [BLACK_HORIZON_V1_SCOPE_CHARTER.md](BLACK_HORIZON_V1_SCOPE_CHARTER.md): coherent outdoor and indoor PBR lighting with sun/sky/IBL/shadows and bounded GI, plus Black-Mesh integration. Design for high-end scalability; THINKCOCO hardware is a development baseline, not a product ceiling. Historic phase labels remain provenance.

**Status date:** 2026-11-17
**Scope:** product direction, system boundaries, engineering doctrine, and phase gates.
**Not this document:** a current task ledger or a session handoff. Use [CURRENT_STATUS](CURRENT_STATUS.md) for implementation truth, [Black Forge](BLACK_FORGE_TASK_ROADMAP.md) for active development tasks, [Bug Towers](PUBLIC_ISSUES.md) for audit findings, and [NEXT](NEXT.md) for the next continuation point. [BACKEND_OPEN_TASKS](BACKEND_OPEN_TASKS.md) preserves detailed Black-Mesh scope and dated evidence.

## 1. Mission

Build an original engine foundation whose most important subsystems are designed from first principles, measured against public prior art, and made to work across a wide hardware spectrum. A public development preview exists, and the original software is available under [0BSD](../LICENSE). The project includes the engine, native/browser backends, asset formats, research, diagnostics, and creator-facing tools.

The defining systems are:

- **Black-Mesh (BM):** the engine's virtualized-geometry crown subsystem, targeting feature breadth comparable to Nanite as a research goal, not a claim of equivalent production capabilities.
- **Black-Horizon (BH):** the dynamic global-illumination system.
- **Black-Upscale (BU):** the engine's own temporal upscaling technology and shared temporal substrate.

A codename describes a goal, not proof that the goal is already shipped. Current implementation truth is in CURRENT_STATUS.md.

## 2. Non-negotiable engineering rules

### Article Zero — original runtime

The core engine systems (RHI, rendering, simulation and engine-owned asset contracts) are independently authored. General-purpose third-party runtime middleware is not permitted by default; build-time tools, operating-system APIs, graphics APIs/drivers, public research and independently authored implementations remain permitted within their respective licenses and boundaries. We study other engines to understand architecture; we do not copy their source.

The current, deliberately narrow asset-ingress dependency scope is:

| Dependency and scope | License / provenance |
| --- | --- |
| ufbx 0.23.1: default FBX parsing (static) | MIT option; [pinned source and license](../engine/third_party/ufbx/README.md) |
| libjpeg-turbo 3.2.2: default JPEG decoding (static TurboJPEG) | IJG and Modified BSD-3-Clause; [license](../engine/third_party/libjpeg-turbo/LICENSE.md), [IJG notice](../engine/third_party/libjpeg-turbo/README.ijg), [pinned source](../engine/third_party/libjpeg-turbo/README.md) |
| Alembic 1.8.13 and Imath 3.1.12: optional bounded Ogawa mesh-cache import (off by default) | BSD-3-Clause for both; [Alembic notice](../engine/alembic_vendor/ALEMBIC-LICENSE.txt), [Imath notice](../engine/alembic_vendor/IMATH-LICENSE.md), [pinned source](../engine/alembic_vendor/README.md) |

These are recorded existing integrations, not a blanket approval of new runtime dependencies. See [asset build configuration](../cmake/BlackAssetImport.cmake), [JPEG build configuration](../cmake/BlackJpegImage.cmake), and [Alembic build configuration](../engine/alembic_vendor/BlackAlembicDependency.cmake). Engine-owned adapters define supported subsets, validation and native formats. The original engine code remains 0BSD; upstream code retains its own terms. Source and binary distributions must retain all applicable upstream notices and satisfy the corresponding license terms. The isolated [3D Crate Lab](3d/crate_lab.md) uses Jolt/Bullet as experimental reference backends and does not change the default engine runtime. Any addition or widening of the dependency scope requires an explicit owner decision, documented license/provenance, integration boundaries and reproducible qualification; it must not bypass the renderer's first-party runtime restrictions.

### Refuse rather than fake

Unsupported operations fail explicitly. A platform capability table distinguishes implemented code from hardware verification. Performance figures are measured; unknown data remains unknown. There is no hidden CPU fallback inside a low-level API that claims native GPU behavior.

### Contracts before subsystem sprawl

Subsystem boundaries, data layouts, state transitions, ownership, lifetime, and failure semantics are written down and tested. Backend implementations may not silently widen the public contract. RHI and Frame Graph are separate contracts.

### Complete capabilities, not stranded fragments

A milestone may be narrow and experimental, but it must name the capability it advances and preserve its limits. A subsystem is not complete merely because one visible demo works. Completion requires production-path integration, correctness and failure-path tests, hardware verification, performance/memory/visual evidence, diagnostics, lifecycle/recovery coverage, and clear documentation.

### Evidence and reproducibility

Every reported result names its workload, build configuration, hardware, method, units, and limitations. Raw records are preserved. CPU wall time, GPU elapsed time, utilization, process VRAM, and allocator-reserved bytes are different measurements and must never be conflated.

### Potato-first as a design constraint

The engine should degrade honestly and remain useful on modest hardware. This is a design objective, not a claim that the current project has met any particular low-end frame-rate target. High-tier capabilities must not be faked on lower tiers.

### Resource safety and laptop discipline

Use bounded work, serialized builds/tests on the reference laptop, and fence-protected GPU memory reuse. Long tests should avoid unnecessary parallel GPU device creation. Remove only processes started by the current task after completion is verified; never terminate unrelated user processes.

## 3. Black Series taxonomy

| Abbreviation | System | Domain | Strategic phase |
|---|---|---|---|
| **BE** | Black Engine | Engine core, RHI, renderer, tools and asset pipeline | Foundation |
| **BM** | Black-Mesh | Virtualized geometry | Year 1 crown |
| **BH** | Black-Horizon | Dynamic global illumination | Year 2 crown |
| **BU** | Black-Upscale | Native temporal upscaler and temporal substrate | Substrate begins in Year 1; product in Year 2 |
| **BR** | Black-Rupture | Physics, stress solver and fracture | Future |
| **BX** | Black-Matter | GPU particles and volumetric effects | Future |
| **BS** | Blackstream | Studio/broadcast application | Separate product |
| **BK** | Blackout Kit | Network/circumvention utility product | Separate product |

Do not conflate BE (Black Engine), BS (Blackstream), and BK (Blackout Kit).

## 4. Black-Mesh product contract

Black-Mesh means the whole virtualized-geometry pipeline, not a cluster builder or culling pass. Its target scope includes:

1. Asset ingestion, validation, preprocessing, and a Black-native representation.
2. Deterministic clustering and hierarchy/LOD generation.
3. Robust conservative bounds and geometric-error contracts.
4. View-dependent traversal and continuous LOD.
5. Correct transitions between neighboring representations.
6. GPU visibility, rasterization, and material resolution.
7. Occlusion and temporal stability.
8. Streaming, residency, memory budgets, and recovery.
9. Renderer integration, diagnostics, visualization, and authoring tools.
10. Repeatable quality/performance/scalability verification.

The product definition and completion checklist are in research/BLACK_MESH_VISION.md. Black-Mesh 1.0 is currently scoped to static meshes; foliage/trees and vegetation-specific thin-geometry, alpha-test, wind/deformation policies are deferred to a later phase. The 10-million-triangle demonstration is a minimum Phase-1 exit gate, not the total definition of Black-Mesh and not permission to leave other core capabilities as stubs.

## 5. Phase gates

### Phase 1.0 — engine and graphics foundation

| Area | State | Gate |
|---|---|---|
| C++23/CMake engine skeleton, math, geometry validation, scene/mesh ownership | Foundation implemented | Maintain contracts and deterministic tests |
| Native RHI implementations (D3D12, D3D11, D3D9, Vulkan, OpenGL) | Implemented with capability differences | Verify per API/version/hardware |
| Browser backends (WebGL 1/2, WebGPU) | Implemented | Maintain browser pixel/runtime checks |
| OpenGL ES | Not implemented | Native Android/EGL backend and hardware test |
| RHI compute/storage/indirect dispatch | Implemented on D3D12/Vulkan only | Harden lifecycle, capability and cross-backend semantics |
| Frame Graph v0.3 | Texture-only, D3D12/Vulkan native path | Buffer resources/hazards and compute scheduling remain future contract work |
| Cold-boot, allocator and memory-pressure goals | Incomplete | Measure all required paths before acceptance |
| Engine diagnostics and broad authoring tools | Partial | Complete user-facing diagnostic and creation workflows |

### Phase 1.1 — Black-Mesh research-to-engine foundations

| Milestone | Status | Boundary |
|---|---|---|
| Spike A — deterministic lossless clusters | Implemented/tested | No production import or streaming |
| Spike B — conservative CPU cluster hierarchy | Implemented/tested | Tree-shaped reference hierarchy; not shared-child deduplicated |
| Spike C — GPU compacted-frontier culling + count-buffer indexed-indirect | Implemented/tested on D3D12/Vulkan | GPU LOD atlas traversal, HZB, visibility/material pipeline and production scale remain |
| CPU simplification + conservative error bound | Implemented/tested on synthetic fixtures | Bounded topology/attributes and offline/reference scope |
| Parent representations + whole-mesh LOD chain | Implemented/tested | Synthetic chain; production asset path and GPU-resident LOD traversal remain |
| Topology-aware recursive spatial LOD | Implemented/tested | Source ancestry and connected merged-level grouping; base Morton ingestion remains |
| Neighbor graph + mixed-LOD stitcher | Implemented/tested | Curved/non-planar, reversed-winding, near-coincident, multi-patch, simple hole-loop and compatible attribute seams covered; complex/multiple holes remain |
| CPU view-dependent mixed-LOD frontier | Renderer-owned per-entity reference/oracle implemented/tested | GPU-resident LOD selection is integrated; CPU path remains the reference/oracle for policy and transitions |
| Persistent multi-resolution GPU LOD atlas | Implemented/tested and consumed by D3D12/Vulkan renderer traversal | Production page residency/streaming, HZB and scale acceptance remain |
| GPU visible-frontier traversal/compaction | Implemented/tested on D3D12/Vulkan | Multi-resolution LOD atlas traversal and paired performance proof remain |
| HZB occlusion | Design/research only | Must be measured and validated |
| Visibility buffer + software rasterization/material resolve | Not implemented | Separate major engineering gate |
| Production-quality attributes, materials and deformation | Partial | Normal/tangent/UV0/material-ID sidecars propagate through clustering/QEM/stitching; production material resolve and skinning/deformation remain |

**Spike naming:** Spike C is the current formal GPU-culling milestone. The detailed implementation report file black-mesh-spike-d-gpu-driven-culling.md retains a historical “Spike D” working title. Do not create a second competing GPU spike number from that filename.

### Phase 1.2 — integration, asset pipeline and acceptance demo

- Black-native .bsx geometry payloads and deterministic import/clusterization.
- Production mesh ingestion with connected-cluster balancing and robust tail handling.
- GPU-resident camera/view-dependent multi-resolution LOD traversal and production transition policy (CPU renderer-owned runtime exists as the reference path).
- Real assets, full attribute/material preservation, and mixed-LOD seams.
- Background streaming, residency/page management, and measured VRAM budgets.
- Cluster/LOD/visibility/streaming debug visualizers and diagnostic tooling.
- At least one repeatable scene with **10M+ source triangles and zero manually authored LODs**, stable quality and frame-time behavior on the defined reference tier.
- Correctness, recovery, memory, image-quality, and performance reports; no unmeasured parity claim.

### Phase-1 completion rule

Phase 1 is not closed by a synthetic fixture, a single frame, a culling-only benchmark, or a single backend. Every required phase gate must be completed or explicitly approved as a scope change. The master product ambition remains the complete virtualized-geometry system described above.

## 6. Later strategic systems

### Year 2 — Black-Horizon and Black-Upscale

Black-Horizon should consume shared Black-Mesh representations where useful. Research areas include SDF tracing, irradiance/probe structures, surface caching, specular fallback, dynamic shadows/AO, and low-end fallback tiers. Black-Upscale's temporal substrate (jitter, motion vectors, history management, variance handling and mip bias) should be developed early enough to support stable BM subpixel behavior; the standalone temporal upscaler is a later product gate.

### Future — physics, VFX and creator systems

Black-Rupture, Black-Matter, and character/animation/audio systems remain research directions until the foundation and first crown meet their gates. Do not let future subsystem lists dilute the current Black-Mesh integration campaign.

## 7. Research doctrine

For each subsystem:

1. Read primary papers, talks, official documentation, and public technical descriptions.
2. Separate verified facts from interpretation and hypotheses.
3. Identify constraints incumbents carry that Black Engine does not need to inherit.
4. Formulate one bounded, falsifiable engineering question.
5. Implement a first-party spike with measurable correctness and cost.
6. Record the method, raw evidence, limitations, and verdict.
7. Adopt only what evidence justifies—including the verdict that an established design is better.

The research index is research/README.md. The archived Gap Map is an older research synthesis, not the current task queue.

## 8. Definition of done

A capability is complete only when:

- Its public contract and ownership/lifetime rules are clear.
- Supported and unsupported cases are explicit.
- Correctness and failure paths are tested.
- The production engine path—not only a standalone spike—uses it.
- Target hardware/backend coverage is recorded.
- Performance and memory are measured against a valid baseline.
- Diagnostics and useful authoring/debug workflows exist.
- Documentation and the next active task ledger are reconciled.

The project chooses completed, integrated quality over accumulating disconnected “implemented” checkboxes.
