# Public benchmark evidence

**30 December 2026** — controlled measurements and scope. No whole-frame FPS, general storage ratio, physical-GPU qualification or production-readiness claim follows from a microbenchmark. The published playable archive predates the current source editor. The latest full Horizon CPU run was performed with the native editor open; ratios compare paths within that same run and earlier faster absolute times are historical.

| Experiment | Measured result | Evidence and scope |
| --- | --- | --- |
| Editable Horizon entities | 3,492 | 3,420 scene objects and 72 player parts; 3,415 embedded source records and 119 materials in the full editor-project fixture. Native full-scene editor fixture, CPU. |
| V5 portable compression | 54.59% smaller | 455,443,562 logical bytes to 206,834,727 stored bytes; 419/435 chunks compressed, exact source/document validation. Latest encode 6,646.14 ms; decode and validation 4,896.71 ms. Full Horizon in-memory encode, Dec 29. |
| V7 multi-scene storage | 50.13% smaller | 413,669,872 V6 bytes to 206,307,420 V7 bytes, two lighting variants, 870 references / 410 unique chunks. Exact stored chunk deduplication, Dec 29. |
| V8 semantic storage | 52.12% smaller | 412,250,040 V7 bytes to 197,392,013 V8 bytes with shifted entity metadata; 16,530 references / 3,989 fragments. Two full Horizon variants, byte-exact reconstruction, Dec 29. |
| Incremental V8 save encoding | 7.05× | 22,694.9 ms eager rebuild vs 3,220.05 ms incremental from the same prepared logical input. 3,986/3,989 fragments reused; output identical. Merged source, single in-memory CPU encode with editor open; not disk save throughput. |
| Lazy scene activation | 2.82× | 14,647.9 ms all archives + startup vs 5,199 ms selected startup only. No inactive archive reconstruction. Merged source, single in-memory CPU measurement with editor open; not UI/GPU loading time. |
| Horizon picking acceleration | 1.59× | 384.209 ms to 241.274 ms total for 12 gallery rays; exact triangle tests 5,670,058 to 2,894,172, same hits. Merged source, full-scene CPU warm picking test with editor open. |
| Directional shadow matrix reuse | 14,107 avoided | 14,672 draws; 566 matrix writes and 14,107 reuses recorded on first native Horizon render. This counter is not FPS. RTX 4060 native D3D12 first-frame trace, Dec 29. |
| Cloud-density CPU microbenchmark | 6–9% faster | Nonempty tested cloud cases; sparse empty-mask cases measured approximately 25–35% faster; tested outputs bit-exact. Isolated CPU benchmark from merged cloud PR #5, not full-frame FPS. |
| Analytic fog CPU microbenchmark | 17.52 → 12.26 ms | 300,000 evaluations in one controlled run; structured output bit-identical, randomized reference quadrature checked separately. Isolated CPU, merged cloud PR #5. |
| Exact WARP restoration | 3,720,804 bytes | Reference, standalone, managed scenes, semantic project and recovery restore byte-identical framebuffer; not physical GPU qualification. Native Direct3D 12 software adapter. |
| Merged native engine binary | 21.34 MB | 21,340,672-byte local Release verification executable; no world assets and not yet a new downloadable release. Merged local source build, Dec 29. |
| Public playable preview | 201.44 MB ZIP | 20,498,944-byte engine executable; entire ZIP 201,440,726 bytes. Earlier Dec 25 release, not the current editor. Verified published archive, Dec 25. |
| GPU-driven shared geometry | 10,485,760 triangles | 32,768 source triangles × 320 instances in bounded shared-static workload; not unique geometry or measured scene FPS. Earlier controlled renderer benchmark. |
| V5 unchanged save chunk reuse | 435/435 chunks | Latest measured full encode 6,646.14 ms and resave 7,593.28 ms; reuse did not make this run faster. Exact output preserved. Merged source, CPU with editor open; one run. |
| D3D12 simple weather shader | 98.81% smaller | 4,972-byte compiled DXBC versus 416,956-byte universal weather shader; exact no-medium / isolated smooth constant-light subset, original 64 midpoint samples. Shader bytecode size, not a frame-time estimate. |
| 2D sparse default broad phase | 0 / 2,188,800 visits | Adaptive versus all-pairs reference over 96 vertically spaced bodies, 120 ticks × four substeps; exact matching poses and empty contact sets. CPU work count, not a timing or dense-scene guarantee. |
| LOD boundary stitching mesh copies | 7 to 4 | Ordinary coarse/fine success path: seven to four complete mesh copies; already matching pair eight to four. Exact stream/material and aliasing checks. Source-level count, not timing. CPU source-level work count, Dec 29. |
| CPU joint-normal skinning | 9.6% lower time | 65,536 vertices, 256 matrices, eight animated frames; seven alternating pairs median 11.96 ms before versus 10.81 ms after. 6,815,744 float values bit-exact. Workload-specific isolated deformation, not FPS. Strict GCC CPU microbenchmark, Dec 29. |
| Tracked source tree | 2,967 files / 126.20 MB | 126,196,952 tracked bytes, including docs, research and tracked binary assets. Excludes Git history and all local artifacts. Exact publication Git tree. |
| Physical text lines | 579,434 | 340,729 engineering code, shader, test and tool lines; includes comments and blanks, not handwritten LOC. Exact source tree classification. |
| Markdown documentation | 701 files | 44,552 physical Markdown lines including tracked wiki. Exact publication Git tree. |

[Native editor engineering evidence](BLACK_ENGINE_EDITOR.md) · [Geometry benchmark](BLACK_ENGINE_BEP003_GEOMETRY_BENCHMARK.md) · [Merged cloud/mesh PR #5](https://github.com/kiacoder/black-engine/pull/5) · [Repository measurements](REPOSITORY_SIZE.md) · [CI status and public showcase](https://kiacoder.github.io/black-engine/) · [Machine-readable benchmark data](PUBLIC_BENCHMARKS.json).
