# CORE frame graph name registration index - 31 December 2026

Audit A9-DEEP-014; starting source d2de0a5fde58a0920f0aba385bd094bf94901e92. [Frame graph](../engine/frame_graph.cpp) · [Header](../engine/frame_graph.h) · [Regression](../tests/frame_graph_tests.cpp).

Resource and pass declarations previously scanned every earlier name, making large construction workloads quadratic. Separate owning exact name indexes are constructed lazily only when a namespace grows beyond 32 elements. Small graphs retain the previous linear check without name-index allocation. Rejected boundary duplicates avoid building the index. Existing declaration vectors remain the authority for stable handle order, names and schedule equality; hash order is never used in compilation. Case-sensitive exact matches, independent resource/pass namespaces, invalid-name/descriptor/pass-mode checks, and unique names remain unchanged. Index construction commits only after a successful append; indexed appends erase an inserted name if vector append throws. 32-bit invalid sentinel capacity is checked before narrowing the successful handle. Copy duplicates the index (no shared mutable state); copy assignment uses copy/swap, moves leave the old graph empty, and Clear resets records and indexes. Allocation failure was reasoned about from the append ordering, not fault-injection qualified.

The regression creates 96 resources and 96 passes, rejects every duplicate around the lazy-index threshold, verifies stable compiled names/handles and separate namespaces, checks independent copy and copy assignment, move constructor/assignment with moved-from reuse, Clear, and case-sensitive comparisons. The existing frame-graph schedule/executor/barrier/cache contracts still pass. Native Windows CPU-only CTest 1/1, GCC 15.2 strict Release and scoped ASan/UBSan executable all passed final source; the regression oracle is a software recording-device test, not native GPU qualification.

## CPU registration A/B

GCC 15.2 -O3, old header and source extracted from d2de0a5 versus final source, seven alternating process pairs per workload. Names prepared before timing, each new graph registers N unique resources and N unique passes, rejects early/late duplicate names and verifies counts and every declaration handle; graph destruction is included, compilation excluded. All 42 runs satisfied the independent exact integer handle-sum oracle and duplicate/count checks. Timings:

| Names per namespace | Repeated graphs | Baseline median | Indexed median |
| --- | ---: | ---: | ---: |
| 16 | 4,000 | 5.29047 ms | 5.12723 ms |
| 128 | 500 | 14.6115 ms | 11.3196 ms |
| 4,096 | 8 | 163.681 ms | 5.91329 ms |

Large registration is 27.68x faster in this controlled fixture; small graph is effectively near parity. Not a compile time, production frame-rate or GPU claim. First candidate timing was separately superseded after avoiding duplicate index construction on the threshold and narrowing only after successful append; all final tests and timings above were repeated. Hosted qualification completed (see below).

## Hosted qualification

Exact published main 2cd370b1fd2aad9e76683c0da2c511580d85742a: all eight push workflows succeeded, checked 2026-12-31 02:25 Tehran. Repository integrity 52852367853; Pages 52852367836; standalone CPU physics 52852367850; WASM 52852367941; Linux CPU research 52852367985; CPU parser sanitizers 52852367766; Windows CPU smoke 52852367756; scene interchange SDK/cache 52852367772. No physical GPU qualification is implied.
