# Black Engine case studies

## A tunable baked sky in Project Horizon (2026-12-20)

Project Horizon injects the approved baked backdrop into native HDR. Matched exterior captures at clear/0 s/60 s verify the Windows Vulkan demo and its animation, not alternate composites or backend parity.

[Case report and limits](../docs/PROJECT_HORIZON_CUMULUS_SKY.md)

These entries describe what specific Black Engine runs measured. They do not extrapolate to production builds or other engines.

## Shared-static Black-Mesh milestone
One 32,768-triangle preprocessed asset was instantiated 320 times. That is 10,485,760 effective source triangles, not 10 million distinct stored triangles and not a count of the triangles ultimately rasterized. The repository records 6,142 page batches, no atlas fallbacks and no streaming failures in the tested gate. The reported GPU p50 was 1.682 ms on D3D12 and 1.653 ms on Vulkan for the scoped workload. Use those numbers only with their fixture definition, not as game frame times. [Project measurement and scope](../README.md).

## V4 conservative tiled direct lighting
The experimental Vulkan capture used 32x32 screen tiles and at most 16 manifest point lights. It used conservative side-plane tests to assign sphere lights to tiles, preserving the per-fragment range check and light order. The CPU oracle tested 315,934 projected sphere points. In two matched native resolution pairs, outputs were exact against that reference; candidate assignments dropped by about 60.5%. The final 1080p measured geometry+resolve was 1.814480 ms for reference and 1.818576 ms tiled, before external CPU upload/assignment costs. That is evidence for correctness and lower candidate counts, not a robust speed improvement. [Full report](../docs/BLACK_ENGINE_RENDERER_FOUNDATIONS_V4.md).

## Project Horizon shadow work
In the local study, very fine shadow ranges removed more submitted geometry but raised draw calls sharply. A bounded envelope yielded a smaller culling gain with fewer draws and tested LDR equality. The result illustrates that tighter spatial culling can lose overall if batching overhead rises. Source geometry, LDR equality, and full HDR equality are separate conditions. [Empirical findings and limitations](../research/22-project-horizon-empirical-findings.md).

## Sparse CCD win, dense CCD holdout
A candidate index sped up a sparse rotating-box scene but did not solve unfinished drift in a dense pile. The separate Jolt/Bullet lab similarly showed that settling and tail latency can favor different solvers. [Read the fixtures and decisions](Physics-Experiments.md).

## How to read future results
Prefer exact render settings and an evidence link to a single result number. Distinguish original/expanded checks, current/archived fixtures, and diagnostic/accepted builds. Don't compare the Windows preview to a later local capture without explicit labels. See the [benchmark protocol](Validation-and-Benchmarks.md).

## Native interchange lessons and reusable qualification (2026-12-22)

Asset case study: four independent real geometry exports, Blender sleeve/face/mixed FBX position oracles, Khronos Fox actual skinning, GPU bounds recovery, package draft failure and final fresh archive 58/58.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)
