# Refinement prefetch map allocation and sorting - 31 December 2026

Audit A8-CORE-LAYOUT-01; starting main 438a1627112abfbb2c88aebf7dab3c6a5755a6df. [Implementation](../engine/black_mesh_page_residency.cpp) · [Regression](../tests/black_mesh_page_residency_tests.cpp).

Hierarchy validation establishes that each coarse cluster belongs to exactly one node. Previously each node sorted and deduplicated its child pages and copied the filtered lists to independent per-cluster vectors, then sorted and deduplicated them again before building the final CSR. The new implementation reuses one child scratch vector, stores each node's sorted unique page list once and references its range from all of that node's coarse clusters. Final CSR population remains in logical cluster order, excluding the cluster's own page with binary search, and base clusters retain empty ranges. Full hierarchy/layout validation and transactional output publication remain in place. This does not modify the runtime request policy or GPU payloads.

The existing deterministic and immediate-child oracle checks passed, plus a separate sorted-set oracle comparing all CSR offsets and IDs under four additional ordinary page sizes (1024, 4096, 16384, 1048576 bytes). Windows CPU-only CTest and fresh GCC 15.2 Release CTest each passed 1/1; strict GCC -O3 -Wall -Wextra -Wpedantic -Werror compilation of the implementation passed; scoped ASan/UBSan instrumented the changed translation unit and complete test executable linked to Release dependency libraries, and passed. No physical GPU qualification.

## Controlled CPU construction A/B

GCC 15.2 -O3, exact original builder extracted from 438a162 (including original validity helpers), compared to current builder in one process with the same previously generated and validated 64x32 grid hierarchy (802 clusters, 164 nodes). Seven alternating pairs per page target, 200 builds per variant per pair. Time includes entire public builder including validation; excludes fixture creation, result comparison and destruction. All 8,400 builds (4,200 each variant) compared complete CSR offsets and page-ID vectors exactly against an independently prepared original result, with zero differences.

| Target page bytes | Pages | Baseline median (200 builds) | Updated median | Lower CPU time | Old staged IDs | New shared-node IDs |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1024 | 802 | 26.3822 ms | 19.3202 ms | 26.8% | 5042 | 753 |
| 4096 | 290 | 24.4021 ms | 19.0799 ms | 21.8% | 2413 | 412 |
| 16384 | 63 | 22.3072 ms | 18.1566 ms | 18.6% | 1110 | 239 |

The old path held 544 nonempty temporary per-cluster lists for each packing. The staged-ID counts compare the old filtered temporary lists with the new shared node list (including own-page IDs prior to final filtering); they exclude final CSR and vector capacity, and are not measured heap or process RSS. Timings apply only to this controlled builder workload, not general load time, renderer FPS or GPU streaming performance. Hosted qualification completed (see below).

## Hosted qualification

Exact published main 33e32aa098f3aa397ef6950eb6ac2db05ed09f22: all nine push workflows succeeded, checked 2026-12-31 03:25 Tehran. Repository integrity 52862463705; Pages 52862463554; standalone CPU physics 52862463582; WASM 52862463935; Linux CPU research 52862463794; CPU parser sanitizers 52862463644; Windows CPU smoke 52862463933; scene interchange SDK/cache 52862463562; software graphics qualification 52862463578. Software graphics is not physical GPU qualification.
