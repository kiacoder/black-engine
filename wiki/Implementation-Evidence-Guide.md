# Implementation evidence: from code to a defensible claim

## December 2026 audit lesson

The December repair cycle distinguished 10/10 exact-source hosted jobs, browser jobs on their actual source revision, real physical framebuffer changes, CPU fixtures, and separate NVDA/high-contrast accessibility. A successful job with a skipped hardware step is not a GPU pass. [Retrospective](../docs/BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md).

A feature name in a roadmap, an algorithm in C++, a passing CPU fixture, a native readback and a reproducible interactive capture are different things. Start at the smallest claim that can fail. The examples below refer to the public source tree. Historical GPU evidence is identified as such; it was not inferred from a CPU test.

| Topic | What to read first | Where evidence stops |
|---|---|---|
| Frame graph | [Resource lifetimes and cache identity](Frame-Graph-Evidence.md) | A compile plan is not execution or memory reuse across arbitrary queues. |
| Geometry | [Projected error and LOD hysteresis](LOD-Error-and-Hysteresis.md) | A scalar error estimator is not proof of crack-free animation or out-of-core streaming. |
| Shadows | [Pages, clipmaps and receiver oracles](Shadow-Atlas-Evidence.md) | Fixture readbacks do not establish production timing or correctness on every camera trace. |
| GI | [Submission, publication and retirement](GI-Publication-and-Fences.md) | The previous result surviving a cancelled update says nothing about light-transport accuracy. |
| Temporal | [The five-pixel-history cases](Temporal-Resolve-Evidence.md) | Controlled readbacks do not establish motion stability on foliage or characters. |

## Fresh verification

Fresh x64 Windows Release build at public source revision [6bb25ef](https://github.com/kiacoder/black-engine/tree/6bb25ef03a4e8788bebb322ba1b6b837978203e3), using CMake, Ninja, and MSVC 19.51.

- **CPU: 7/7 passed.** Frame graph; Black-Mesh LOD selection, hierarchy, and transitions; Black-Horizon atmosphere, shadow pages, and GI scheduling.
- **Native GPU:** 7/7 passed.
  - black horizon shadow clipmap d3d12 : Passed.
  - black horizon shadow clipmap vulkan : Passed.
  - black horizon shadow atlas receiver d3d12 : Passed.
  - black horizon shadow atlas receiver vulkan : Passed.
  - black horizon shadow atlas d3d12 : Passed.
  - black horizon shadow atlas vulkan : Passed.
  - black horizon temporal resolve gpu : Passed.

This result is scoped, not the whole suite, and does not qualify a release. Use the [benchmark methods](Validation-and-Benchmarks.md) to choose tests for a performance claim and [the repository research atlas](Repository-Research-Atlas.md) to follow older results.

## Native interchange lessons and reusable qualification (2026-12-22)

Start with analytic and independent exporter or licensed model oracles, verify supported/refused semantics, native image pair and actual edit undo/reload, source-independent cook and archive, exact commit and named platform evidence.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)
