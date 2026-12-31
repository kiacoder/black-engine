# Exact Black-Mesh triangle coverage with packed scratch storage

Audit A8-CPU-FALLBACK-01. Both generic hierarchy base-ancestry proof and pinned fallback frontier proof previously allocated one byte per source triangle. The [shared exact coverage helper](../engine/black_mesh_triangle_coverage.h) now needs 8 * ceil(N / 64) bytes of logical word storage, plus constant bookkeeping. It rejects out-of-range or repeated IDs, proves all full words and the valid tail bits, and preserves transactional fallback output. A contiguous initial run is represented by its exact prefix length until a gap occurs; at that point it is materialized once into the allocated words. No sampling, hash collision or weakened validation. Root cluster, layout, extended-skin, and pinning checks are unchanged.

The word storage at 1,000,003 triangles is 125,008 versus 1,000,003 bytes and at 8,000,003 is 1,000,008 versus 8,000,003 (approximately 87.5% smaller in both). Allocation overhead, the hierarchy, other validation structures, and whole-process RAM are not included. Very small domains are rounded to one word. No changed file format, GPU ABI, resident payload budget or overall renderer FPS claim.

## Isolated CPU timing and tradeoff

[Reproducible standalone benchmark](../tools/benchmark/triangle_coverage_bench.cpp); from repository root on GCC:

    g++ -std=c++23 -O3 -Wall -Wextra -Wpedantic -Werror -Iengine tools/benchmark/triangle_coverage_bench.cpp -o triangle_coverage_bench
    ./triangle_coverage_bench

Seven alternating paired runs after one warmup, same dense ID list, allocation and complete proof included, deterministic shuffled order (seed 42). GCC 15.2 on local WSL. All proofs matched.

| Source IDs | Ordering | Byte oracle median ms | Packed prefix median ms |
| ---: | --- | ---: | ---: |
| 1000003 | linear | 0.305849 | 0.447949 |
| 1000003 | shuffled | 0.776713 | 0.766315 |
| 8000003 | linear | 3.46638 | 4.23438 |
| 8000003 | shuffled | 11.7265 | 6.79454 |

This is a RAM optimization with a measurable linear-visit CPU cost, near parity for the smaller shuffled list and a roughly 42% lower median for the larger shuffled list. An earlier packed-only prototype without the prefix shortcut was about 1.05 ms versus 0.34 ms for the small linear case and 9.02 versus 3.71 ms for large linear; it was not retained. Timing is synthetic isolated proof cost, not hierarchy construction, load latency, whole-frame performance, GPU performance, or a universal speedup.

## Acceptance

The [page residency test](../tests/black_mesh_page_residency_tests.cpp) compares packed visits against a byte oracle for eleven domain sizes including zero, word boundaries, and 1,000,003 IDs, checks UINT32_MAX word-count arithmetic without allocating at that size, exercises missing/duplicate/out-of-range IDs, then tests prefix-to-bitmap transitions at seven boundaries and sorted completion. Existing real hierarchy/frontier proof, exact fallback coverage and duplicate/missing coarse ancestry rejection with unchanged output stay active.

Final Windows CPU CTests and GCC Release each 2/2 (GPU LOD hierarchy and page residency); strict GCC warnings for changed TUs and scoped ASan/UBSan (both changed implementation TUs plus residency test, Release dependencies) passed. Native software WARP asset gate 1/1 in 1.89 s with explicit verified software adapter receipt. No physical GPU test or GPU timing. Actual Emscripten 7.0.0 cooperative Node page reader passed exact legacy/extended payload, budgets, cancellation, restart, failure, fallback and eviction/reload. Documentation 729 files/3962 references, canonical text 2456, storage and showcase 228 findings/32 metrics passed locally. Exact feaa08263c64befa4f08591c492073e109d8a3c9 passed all nine hosted workflows: [integrity](https://github.com/kiacoder/black-engine/actions/runs/52896837000), [Windows](https://github.com/kiacoder/black-engine/actions/runs/52896837020), [interchange](https://github.com/kiacoder/black-engine/actions/runs/52896836983), [Pages](https://github.com/kiacoder/black-engine/actions/runs/52896836918), [standalone physics](https://github.com/kiacoder/black-engine/actions/runs/52896837004), [software graphics](https://github.com/kiacoder/black-engine/actions/runs/52896837007), [browser](https://github.com/kiacoder/black-engine/actions/runs/52896836977), [Linux](https://github.com/kiacoder/black-engine/actions/runs/52896836946), and [sanitizers](https://github.com/kiacoder/black-engine/actions/runs/52896837129). No hosted physical-GPU qualification is implied.
