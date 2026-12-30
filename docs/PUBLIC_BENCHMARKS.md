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
| Directional shadow matrix reuse | 14,107 matrix reuses | 14,672 draws; 566 matrix writes and 14,107 reuses recorded on first native Horizon render. This counter is not FPS. RTX 4060 native D3D12 first-frame trace, Dec 29. |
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
| 2D entity slot allocation | 49.68 to 0.89 ms | 20,000 appends; 4,000 sparse slot reuses 9.717 to 0.053 ms. Seven alternating pairs; exact replacement IDs/generations; creation only, destruction excluded. Local GCC 15.2, Dec 30. [Evidence](BLACK_ENGINE_CORE_SCENE2D_RECYCLE_2026-12-30.md). |
| 2D static world-transform cache | 24.63 to 6.06 ms | 20 static frames of 4,096 sprites, 64 ancestors each, seven alternating pairs; exact prepared frame data. Warm CPU collection only, not FPS or changing-scene performance. [Evidence](BLACK_ENGINE_CORE_SCENE2D_WORLD_CACHE_2026-12-30.md). |
| 2D ordered draw preparation | 27.53 to 1.30 ms | 20 queues of 16,384 draws; shuffled 24.88 to 15.92 ms. Seven alternating pairs, full-field fingerprints matched. Isolated CPU preparation, not FPS. [Evidence](BLACK_ENGINE_CORE_DRAW_QUEUE_2026-12-30.md). |
| 2D CPU reference raster | 7.05 to 6.02 ms | Eight 256×256 frames, untextured median; nearest 25.28 to 22.49 ms and linear 47.11 to 44.83 ms. 21 images byte-exact, seven alternating pairs. Not production FPS. [Evidence](BLACK_ENGINE_CORE_REFERENCE_RASTER_2026-12-31.md). |
| Tracked source tree | 2,968 files / 125.99 MB | 125,992,753 tracked bytes, including docs, research and tracked binary assets. Excludes Git history and all local artifacts. Exact 02bc48e Git tree. |
| Physical text lines | 585,738 | 346,998 engineering code, shader, test and tool lines; includes comments and blanks, not handwritten LOC. Exact 02bc48e source tree classification. |
| Markdown documentation | 702 files | 44,587 physical Markdown lines including tracked wiki. Exact 02bc48e Git tree. |

## How to interpret the counters

The [renderer](../engine/renderer.cpp) decides whether to write or reuse a matrix before testing whether the retained index range requires a draw. The December trace reports 566 writes + 14,107 reuses = **14,673 matrix decisions**, distinct from 14,672 draws. The [grounding test](../tests/project_horizon_grounding_tests.cpp) compares decisions with the unoptimized write count. The aggregate trace cannot identify which operation accounts for the difference.

The final three repository rows use [commit 02bc48e](REPOSITORY_SIZE.md). The documented UTF-8/NUL-free classifier reproduces 2,968 files, 125,992,753 bytes and 585,738 text lines. Five vendor Markdown files account for the difference between 697 non-vendor pages and 702 total pages. The later documentation review is not counted in this pinned snapshot. The historical tool separately reports 585,775 physical lines under its different text-decoding rules.

[Native editor engineering evidence](BLACK_ENGINE_EDITOR.md) · [Geometry benchmark](BLACK_ENGINE_BEP003_GEOMETRY_BENCHMARK.md) · [Merged cloud/mesh PR #5](https://github.com/kiacoder/black-engine/pull/5) · [Repository measurements](REPOSITORY_SIZE.md) · [CI status and public showcase](https://kiacoder.github.io/black-engine/) · [Machine-readable benchmark data](PUBLIC_BENCHMARKS.json).
