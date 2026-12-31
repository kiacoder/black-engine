# CPU page residency indexes - 31 December 2026

Audit A8-CPU-LRU-01; starting main 33e32aa098f3aa397ef6950eb6ac2db05ed09f22. [Implementation](../engine/black_mesh_page_residency.cpp) · [Contract](../engine/black_mesh_page_residency.h) · [Regression](../tests/black_mesh_page_residency_tests.cpp).

The CPU page residency owner now maintains an indexed min-heap of unpinned resident pages ordered by (last touch serial, page ID). Admission and budget trimming remove the oldest entries without rebuilding a full candidate list, sorting all residents or repeatedly scanning the page table. Both increasing and decreasing touch serials repair the heap; equal serials still evict the lower logical page ID first. Pending pages use a dense active prefix with per-page positions for constant-time membership transitions. Sparse enumeration sorts only the active IDs; dense enumeration retains an ordered linear pass. Pinned pages never enter the heap. Invalid request/commit/touch/abandon behavior, budgets and checked byte arithmetic, stable pending order, and resident/eviction counters are unchanged.

Four fixed-size vectors are allocated during Initialize (24 bytes of logical element storage per page on the measured 64-bit platform, excluding vector headers/capacity/allocator overhead). Initialization now copies the cluster map before publishing any replacement, so additional allocations do not introduce a partially published initialization. No mutation after initialization needs extra allocation for heap or pending bookkeeping. The extra retained memory is a deliberate tradeoff, not an RSS reduction. This change concerns CPU page residency; GPU upload/cache/driver qualification is separate.

The independent linear reference covers dense request enumeration, complete budget trim, and 5,000 seeded mixed request, commit, touch, abandon and budget operations with tied/backward serials, checking every page state, exact ordered pending IDs, bytes, budget and eviction counts after every operation. It also checks copied owners do not change the original. Existing residency and page-reader tests passed: Windows CPU-only 2/2, fresh GCC 15.2 Release 2/2. Strict GCC -O3 -Wall -Wextra -Wpedantic -Werror builds of both exact baseline and updated benchmark implementations succeeded. Scoped GCC ASan/UBSan instrumented the modified translation unit and full residency test linked with Release dependency libraries, and passed.

## Isolated CPU A/B

Actual baseline implementation/header extracted from exact 33e32aa, compared with current code using GCC 15.2 -O3 and identical dependency libraries. Seven alternating process pairs, ordinary synthetic layouts with one 4096-byte cluster per page, page zero pinned; setup/output checks excluded from timed intervals. Each pair compared the serialized final budget, resident/pinned bytes, resident/eviction counts, every logical page state and ordered pending list for all four workloads: 443,072 bytes per pair, 3,101,504 bytes total, zero differences. Pending results were checked on every enumeration (28,000 per workload across both variants). Seeded regression checks intermediate states separately.

| Workload | Baseline median | Updated median | Ratio |
| --- | ---: | ---: | ---: |
| Trim 8192 resident pages to 2048 | 53.5721 ms | 0.276639 ms | 193.65x |
| 3000 request/commit/touch sequences, 8192 pages, 257 resident budget | 20.7731 ms | 0.071942 ms | 288.75x |
| 2000 sparse pending enumerations, 32768 pages, 64 pending | 21.1438 ms | 0.182316 ms | 115.97x |
| 2000 dense pending enumerations, 4096 pages, 2048 pending | 4.14536 ms | 4.04075 ms | near parity |

These fixtures intentionally isolate page policy bookkeeping and do not time actual disk I/O, mesh decode, GPU upload, renderer frame rate or general scene streaming. No physical GPU claim. Hosted qualification completed (see below).

## Hosted qualification

Exact published main 318854c38e409d259b95dd73afeac430099ff50d: all nine push workflows succeeded, checked 2026-12-31 03:55 Tehran. Repository integrity 52865690337; Pages 52865690372; physics 52865690321; WASM 52865690377; Linux CPU research 52865690330; CPU parser sanitizers 52865690383; Windows CPU smoke 52865690281; interchange 52865690389; software graphics 52865690376. Software graphics is not physical GPU qualification.
