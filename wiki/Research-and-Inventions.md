# Kiacoder's research and inventions register

This register credits and tracks Kiacoder's project work separately from the published literature that inspired it. Terms such as *original experiment* and *project design* describe authorship and scope; they do not assert patent novelty, exclusivity, or parity with another engine. New entries should identify evidence rather than inheriting the status of the whole project.

| Record | Current evidence class | What the evidence supports | Follow-up |
|---|---|---|---|
| KI-001 Black-Mesh | Implemented, bounded native evidence | Shared-static cluster hierarchy, BSX residency and GPU-driven culling/draw path on tested Vulkan and D3D12 configurations | Test dynamic rigs, alpha foliage and alternate hardware separately |
| KI-002 Black-Horizon | Implemented foundations and opt-in experiments | Physical atmosphere foundations and scoped native lighting, visibility and weather work | Keep acceptance fixtures for full scene weather and indirect light independent |
| KI-003 Frame-graph/RHI contracts | Design contract and implemented portions | Resource ownership, lifetime rules and backend capability tiers; tested paths depend on backend | Define and test exact boundaries before exposing features broadly |
| KI-004 Station 04 tiled PBR | Bounded Vulkan experiment | Exact output under tested conditions and reduced candidates, not a robust frame-time win | Profile list construction and dense cases independently |
| KI-005 Radiance interval and sparse-probe study | Research / CPU references | Candidate representations and independently authored numerical checks | Validate against native capture and physical reference |
| KI-006 2D vector/sprite pipeline | Design proposal / CPU reference | Stable compositing order, coverage and texture contracts | Prototype raster/animation on a fixed timeline fixture |
| KI-007 Creative tooling and animation | Research / design | Capture, editing and animation workflow proposals | Document real runs before promoting any design to implementation |
| KI-008 Visual Guardian | Development validation approach | Evidence-oriented checks for render buffers and repeatable fixtures; not a claim that the public v4 ZIP meets newer internal gates | Publish matched evidence and keep archived baseline separate from current results |

## Recent applied case studies

- [Shared sky in two renderers](Shared-Sky-Playbook.md): applied asset and configuration design with a verified native Windows Vulkan case. Not a real-time volumetric renderer or an editor release.
- [Measured physics tradeoffs](Physics-Experiments.md): optional CPU experiments, a dense-scene negative result, and a narrow 3D reference comparison.

## Add a finding
Use the [record template](Research-Record-Template.md), include an exact reproducible scope, and link related literature. A negative result is an entry if it changes the project's choices. Keep unreviewed materials out of public entries. A contribution can be a new implementation, a measurement, a failed experiment or a clearer test; it need not be labeled an invention.

**Primary project records:** [original research index](Original-Research-Index.md), [Black-Mesh findings](../research/BLACK_MESH_FINDINGS.md), [Horizon lighting foundations](../research/21-black-horizon-v1-lighting-foundations.md), [RHI contract](../docs/RHI_CONTRACT.md), [creative and rendering research](../research/README.md).

## Native interchange lessons and reusable qualification (2026-12-22)

Native asset pipeline now carries evidence across CPU source, GPU resident real PBR rendering, editable project, self-contained versioned data and deterministic archive. Research ideas outside declared profile remain proposals.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).
