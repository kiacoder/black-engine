# Research integration and implementation readiness

2026-12-01, second research wave. This document distinguishes the published research checkpoint from the more advanced local engine. The prior GitHub commit 6c6a409 published research and documentation, not the full local renderer. Older implementation records retain their original scope.

## Current local evidence

| System | Confirmed local evidence | Not yet qualified |
|---|---|---|
| Scene | Station 04 v63: 2,635,790 source triangles; 146,860 local GI triangles; 16 full-HD views; 12 sampled interior camera origins pass clearance. | Comprehensive geometry intersections, movement routes, material quality. |
| GI | Conservative static leaf-candidate cache; v25 sampled and image equality results; v28 tight cache with reflections. | Dynamic GI, reduced-resolution reconstruction, full D3D12 parity, hard visibility discontinuities. |
| Reflections | Geometry-aware static Vulkan variant; v28 paired 720p medians 20.497/20.673 ms with GI in original room. | Roughness convolution, accurate secondary textures, dynamic objects, independent reflection pass. |
| Temporal | v22 camera-only world reprojection, depth rejection and history reset, five native synthetic GPU cases. | Jitter, per-object motion vectors, moving geometry, full temporal antialiasing and upscaling. |
| Bloom | v21 optional HDR sparse gather and filmic composite. | Multiresolution pyramid and full backend qualification. |
| Point shadows | Optional bounded emitter-radius filtering. | Efficient realistic penumbra, integration with cached GI and dynamic casters. |
| Black Cinema / animation / 2D / procedural SDK / AI | Proposed contracts and standalone CPU oracles. | Runtime implementation, native visuals, real model adapter integration and editor. |

Latest repaired scene full-lighting median 25.420 ms at 720p (approximately 39.3 GPU-equivalent FPS). The five-ray GI footprint experiment cost 44.521 ms and was reverted. No measured native 1080p 120 FPS, no full suite rerun in this research wave. The source check confirms opt-in nativeTemporalResolveV1 and nativeHdrBloomV1 fields default false, nativePointShadowEmitterRadiusV1 defaults zero, and temporal-reprojection is an explicit graph pass in the local renderer. Cached GI shader selection depends on field version. These checks are not a replacement for a clean-checkout build. Evidence: [v31 scene repair](BLACK_HORIZON_QUALITY_V31_SCENE_REPAIR.md). Other historical local records are under docs/BLACK_HORIZON_QUALITY_V22_TEMPORAL_VALIDATION.md, V25, V28 and V30; those records and the associated source may be outside the published checkpoint.

## Architecture dependencies and research gates

| Work package | First executable acceptance | Main risk / fallback |
|---|---|---|
| Reduced-resolution lighting | One metadata pass with depth, normal and stable object ID; CPU/GPU reconstruction parity on static geometry; timed full-rate comparison. | Existing one-target pipeline contract; start with explicit additional pass and do not assume MRT support. Keep old forward path. |
| 2D engine | Native orthographic quads, exact half-open coverage and stable alpha compositing on odd-size targets. | Keep direct CPU list and unlit fallback; no requirement for GI or compute. |
| 2D GI | Analytic segment visibility reference, ordered interval composition, then angular/spatial approximation. | Cross-probe interpolation leaks and memory per level; compare against dense reference. |
| Black Cinema | Pure deterministic property sampling, camera cuts, exact rational audio mapping and versioned clips. | Scrub side effects and nested time remapping; separate event playback. |
| Procedural modeling | Parameterized primitive/profile exports, topology checks, native preview, clearance and regeneration. | Invalid meshes, units and topology; immutable recipes and transactional asset promotion. |
| AI model integration | Mocked agent reads snapshot, proposes a typed edit, dry runs, applies authorized revision and undoes it. | Generated artifacts and scripts untrusted; enforce permissions and budgets outside model. |
| Learned motion and mesh generation | Offline candidate clip/mesh, explicit provenance and independent validation. | Large VRAM, dependency licenses and nondeterminism; authored fallback and code-first generation. |

## Second-wave measurements (CPU only)

See [frontier reference script](../research/experiments/frontier_reference_spikes.py) and [results](../research/experiments/frontier_reference_results_2026-12-01.json). Six suites passed, in addition to eight earlier suites. Stable rectangle bins reduced candidate checks from 670140 to 29003, not elapsed time. Interval composition maximum FP64 regrouping error 1.776e-15; 1500 sampled cubic bounds checks, 12000 quaternion cases, 20000 timeline seeks and 10000 nonlinear shading-order pairs passed. These are isolated algorithms, not native runtime functionality.

## Prioritized research follow-through

1. Preserve current local implementation and organize a reproducible source checkpoint independently of documentation.
2. Implement standalone 2D segment-ray reference and native quad fixture, not a full radiance cascade prematurely.
3. Add rendering metadata pass, timing scopes and reduced-resolution GI candidate against full-rate oracle.
4. Implement code-first geometry contract and Black Cinema pure evaluation runtime with the CPU oracles as independent tests.
5. Attach model adapters only after validation, permission and resource-budget gates exist.

Full roadmap: [746 tasks](BLACK_ENGINE_MASTER_ROADMAP.md). Research wave one: [coverage](../research/RESEARCH_COVERAGE_2026-12-01.md). Wave two: [radiance transport](../research/28-radiance-transport-deep-dive-2026-12-01.md), [2D vector and sprite pipeline](../research/29-2d-vector-rendering-and-sprite-pipeline-2026-12-01.md), [creative animation and models](../research/30-creative-animation-and-generative-models-2026-12-01.md). Research documentation is a milestone, never automatic completion of runtime tasks.
