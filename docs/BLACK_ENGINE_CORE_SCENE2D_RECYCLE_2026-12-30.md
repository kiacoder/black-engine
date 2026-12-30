# CORE 2D scene entity recycling - 30 December 2026

Audit A5-F-41; baseline 2ab18bb38e22ebfd336e4f95f22ced10233ee871. [Scene implementation](../engine/2d/scene2d.h) · [Hardening tests](../tests/2d/hardening_tests.cpp).

Previously, every create scanned slots in ascending order, even when none were free. The revised allocator keeps a minimum-index heap of reusable slots, so append is amortized constant time and recycle logarithmic in the number of free entries. Slots retain the old lowest-index order, per-scene identity and generation checks; exhausted generations are retired. Heap capacity grows geometrically on append, keeping valid destruction allocation-free as before. Child detachment still scans slots and is not optimized here. Additional storage is one 32-bit heap index per reserved slot, plus vector bookkeeping.

The regression exercises 257 slots over eight cycles of 97 releases in permuted order, and checks duplicate destruction rejection, invalid creation without consuming a free slot, exact recycled index/generation, stale handles, transform reset, child detachment, and append after all holes are filled. Windows MSVC Release passed eight named CTests; fresh Ubuntu WSL GCC 15.2 Release passed the same eight executables. The hardening executable reports 3,427 checks on both.

## Isolated CPU A/B

Same translation unit, original header at the baseline and new header, GCC 15.2 -O3, seven alternating pairs. Each pair creates 20,000 entities, destroys every fifth entity in descending order outside the timed region, then creates 4,000 replacements in ascending lowest-slot order. All replacement indices and generations match; checksum 39,990,000 and final size 20,000 in every run.

| Operation | Original median | New median |
| --- | ---: | ---: |
| Append 20,000 entities | 49.681 ms | 0.885890 ms |
| Reuse 4,000 holes | 9.71731 ms | 0.053051 ms |

These are isolated creation timings on a synthetic fixture, not editor FPS, end-to-end churn, or destroy-time results. Local builds were also running. The measured effect follows elimination of the repeated linear scan; actual gains depend on scene size, fragmentation and platform. Hosted qualification is pending.

## Hosted qualification

Exact 2e2f32a50bf684169688c7cf1d99d66be0479ebb passed all eight triggered workflows: Windows, Linux, scene interchange, standalone physics, WASM, CPU parser sanitizers, repository integrity and Pages. Linux run 52821478377 attempt 1 was cancelled during the Clang dependency installation while GCC completed successfully. Attempt 2 reran the cancelled job and both GCC and Clang have successful conclusions. The original cancellation is recorded, not treated as a successful initial run. A5-F-41 is published verified.
