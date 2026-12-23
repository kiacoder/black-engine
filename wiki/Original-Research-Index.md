# Original Black Engine research catalogue

## Recent implementation note (2026-12-20)

The current playable mountain-base cumulus sky is indexed as implementation evidence, not a new paper, publication, or full weather simulation.

[Project Horizon implementation](../docs/PROJECT_HORIZON_CUMULUS_SKY.md)

This catalogue links already-public project notes. Each entry keeps the original title and evidence context. Survey, spikes, authored hypotheses, and implementation evidence are distinct. See the [research and inventions register](Research-and-Inventions.md) for a curated status view.

For paper-by-paper summaries, start at the [research library](Research-Library.md). For the full set of tracked public Markdown, see the [public document inventory](Public-Document-Inventory.md).

## Rendering foundations and technique surveys

- [Real-Time Geometry Virtualization — State of the Art](../research/01-geometry-virtualization-sota.md)
- [Black Engine Research — 02: Real-Time Dynamic Global Illumination, State of the Art (Low-End Focus)](../research/02-dynamic-gi-sota.md)
- [Black Engine Research 03 — System-Level Memory & Native Upscaler Support (SOTA)](../research/03-memory-and-upscaling-sota.md)
- [Black Engine Research 04 — Wild-Card Frontier: Post-Triangle and Post-Pipeline Rendering](../research/04-wildcard-frontier.md)
- [Black Engine Research 05 — Physics & Destruction: Beyond Rigid-Body Incumbents](../research/05-physics.md)
- [Black Engine Research 06 — Character Animation: Skeletons, Skinning and the VTuber Problem](../research/06-characters.md)
- [Black Engine Research 07 — Materials, Textures & Transparency](../research/07-materials.md)
- [Black Engine Research 08 — Reflections, Many-Lights & Post-Processing/AA](../research/08-reflections-lights-post.md)
- [Black Engine Research 09 — Shadows & Terrain](../research/09-shadows-terrain.md)
- [Black Engine Research 10 — Audio & VFX (BX + the Black-Echo audio fabric)](../research/10-audio-vfx.md)

## Geometry, lighting and engine literature

- [Black Engine Research 11 — Nanite Deep Dive (2024–2026 developments)](../research/11-nanite-deep.md)
- [Black Engine Research 12 — Lumen Deep Dive (update talks, surface cache internals, probe evolution)](../research/12-lumen-deep.md)
- [Black Engine Research 13 — The Corners: Lumen Graveyard (full read) + Simplification + Honest Gap Ledger](../research/13-corners.md)
- [Black Engine Research 14 — Lumen SIGGRAPH 2022 Deck: Full Read Notes](../research/14-lumen-deck-notes.md)
- [Black Engine Research 15 — DDGI Internals + Occlusion-Culling Lineage (ledger items #2 & #3)](../research/15-ddgi-culling.md)
- [Black Engine Research 16 — GigaVoxels DP (2024): Detailed Paper Read](../research/16-gigavoxels-dp.md)
- [Black Engine Research 17 — Advances in Real-Time Rendering Archive Catalog & Crawl Ledger](../research/17-advances-archive-catalog.md)
- [Black Engine Research 18 — Upgrading PSSR: a primary-source reading](../research/18-pssr-deep.md)
- [Competitor Intelligence: Unreal, Unity, and Godot — 2026-11-15](../research/19-competitor-cheat-codes-unity-godot-unreal.md)
- [Black-Mesh Continuous LOD and GPU LOD Atlas — Engineering Record](../research/20-black-mesh-continuous-lod.md)

## Design, experiments and frontier studies

- [Black-Horizon v1 (Horizon One) — Lighting Systems: Research-to-Implementation Map](../research/21-black-horizon-v1-lighting-foundations.md)
- [Project Horizon — empirical rendering research and hypotheses](../research/22-project-horizon-empirical-findings.md)
- [Rendering frontiers: 3D and 2D light transport, GPU scheduling and temporal reconstruction](../research/23-rendering-frontiers-2026-12-01.md)
- [Black Cinema, animation and 2D engine research](../research/24-black-cinema-animation-2d-2026-12-01.md)
- [Code-first procedural modeling and AI creative integration](../research/25-procedural-modeling-ai-2026-12-01.md)
- [Platform, production and evidence research](../research/26-platform-production-research-2026-12-01.md)
- [Acceptance fixtures and documentation design](../research/27-acceptance-and-documentation-design-2026-12-01.md)
- [Radiance transport frontier: intervals, sparse probes and temporal reuse](../research/28-radiance-transport-deep-dive-2026-12-01.md)
- [2D graphics frontier: vector coverage, stable tile bins, sprite atlases and hybrid lighting](../research/29-2d-vector-rendering-and-sprite-pipeline-2026-12-01.md)
- [Creative systems: exact timeline semantics, constrained motion and generator deployment](../research/30-creative-animation-and-generative-models-2026-12-01.md)

## Supporting registers and Black-Mesh experiments

- [Black-Mesh — consolidated engineering findings](../research/BLACK_MESH_FINDINGS.md)
- [BLACK-MESH — PRODUCT VISION & COMPLETION CONTRACT](../research/BLACK_MESH_VISION.md)
- [Black Engine research library](../research/README.md)
- [Research and documentation coverage registry](../research/RESEARCH_COVERAGE_2026-12-01.md)
- [Black-Mesh RHI Compute + Buffer-Graph Contract Proposal](../research/black-mesh-rhi-compute-contract-proposal.md)
- [Black-Mesh Spike A — deterministic cluster builder](../research/black-mesh-spike-a-cluster-builder.md)
- [Black-Mesh Spike B — bottom-up cluster hierarchy](../research/black-mesh-spike-b-cluster-hierarchy.md)
- [Black-Mesh Spike C — conservative CPU frustum reference and GPU-path audit](../research/black-mesh-spike-c-culling.md)
- [Black-Mesh GPU Spike D — GPU hierarchy culling and indexed-indirect rendering](../research/black-mesh-spike-d-gpu-driven-culling.md)

Source measurements and experiment packages remain in their original locations. This index does not publish private notes, copied papers, or unreviewed local inventions.

## 2D physics follow-up (2026-12-17)

Review-branch follow-up, not a retroactive change to the public catalogue: [Rigid-body physics evidence and roadmap](../research/physics-rigid-body-roadmap-2026-12-17.md).

## Native interchange lessons and reusable qualification (2026-12-22)

New applied native importer research synthesis and acceptance template connect source semantics, implementation contracts, developer experience, production evidence and remaining scope.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](../docs/research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).
