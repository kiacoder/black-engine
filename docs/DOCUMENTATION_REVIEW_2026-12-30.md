# Black Engine documentation review - 30 December 2026

This is a bounded documentation audit, not a certification of every factual claim or production capability. The original structural review covered 701 tracked Markdown files on 8cb72d9. The source-qualified GPU repair 02bc48e added one report (702 tracked Markdown files before this review report). The [immutable pre-review tree](https://github.com/kiacoder/black-engine/tree/02bc48ed8bfcc0b99e207e1935d7f744e74ee4cf) preserves all original text, including duplicated and historical observations consolidated in this pass.

## Coverage and evidence

| Check | Result | Interpretation |
| --- | ---: | --- |
| Original Markdown inventory | 701 | All structurally scanned; 1,528 source/tool files indexed as initial evidence |
| Direct tracked source-path matches | 212 | Reference does not certify every prose claim |
| Identifier-overlap matches | 407 | Heuristic rather than direct verification |
| No direct match | 82 | 75 authored pages received targeted edits; seven upstream license/asset-attribution files remained unchanged |
| Prior agent's local documentation changes | 226 | Preserved as a patch before continuation |
| Current source-pinned Git revision reference scan | 379 distinct, 411 file-reference occurrences | All referenced commit objects present locally at time of scan |
| Current Markdown table-shape scan | 0 mismatches | Structural check, not semantic proof |
| Signed percentage candidate scan | 4 reviewed | All four Wave 1 benchmark deltas used the historical denominator; clarified formula and sign |
| Wiki Python examples | 15/15 | Independently rerun in a temporary directory, zero exceptions |
| Documentation checker unit tests | 2/2 | Passed |
| Final staged documentation inventory and links | 703/703 reachable; 3,630 references, zero errors | All local Markdown pages reachable from README; UTF-8/target checks pass |
| Research reference suites | 14/14 groups | Independently rerun, both JSON objects exactly equal saved results |
| Historical raw image/timing recheck | 34 paired 48-sample CSVs, selected image controls exact | Recomputed medians from raw samples; no fresh GPU performance claim |
| Public showcase preview | 17 canonical pages, 956 local links/fragments | Sitemap and self-test pass; 228 issue records and 22 benchmark records |
| Staged repository budget | PASS | Existing caps and payload identities unchanged |

The preceding reviewer's saved output recorded 74/74 selected engine tests (36 existing Windows Release, five weather, 33 fresh standalone 2D) plus six focused regression tests in a later pass. Existing-build tests are not proof that every source edit was rebuilt. The earlier reviewer also ran 14 deterministic CPU research experiments, cross-checked 76 latency rows, recomputed image differences and paired medians from saved local artifacts, and compared bundled attribution text and fixture contents. The continuation independently reproduced the two saved JSON research objects (8 + 6 groups) and rechecked 34 paired 48-frame timing CSVs plus the V20 reflection and V22 temporal image counts, including 833,135 changed reflection pixels, 647,436 in the bottom 380 rows, and 10,165/40 motion/reactive threshold events. It reran all 15 wiki examples. None is a fresh GPU performance run. Some historical artifacts are local rather than distributed.

## Concrete corrections and lessons

- The point-shadow receiver table occupies 80 bytes and has 16-byte alignment, confirmed directly by the [source declaration and size assertion](../engine/black_horizon_local_shadow.h). "80-byte aligned" was incorrect.
- Preserved both inconsistent GI traversal timing signs and the rejection decision. Distinguish reference-image error from pixels changed between two implementations. Preserve unrounded medians and a valid timing denominator. Tiny cache timings below 0.001 ms must not become zero through display rounding.
- The [GPU qualification report](GPU_SHADOW_QUALIFICATION_2026-12-30.md) supersedes the earlier unfinished 29/31 candidate. Exact published 02bc48e passed all 43 local native checks and ten hosted push workflows plus the dynamic main check. GitHub #7 is a scoped repair; #8 is a completed bounded investigation, not a second confirmed bug fix. No audit record is promoted purely from issue closure.
- [Repository measurements](REPOSITORY_SIZE.md) use the measured immutable 02bc48e tree, not the changing working directory. Engine source, generated shader files, vendor files, text and binaries are classified separately; the historical line-count tool uses a different decoder.
- All historical release, GPU and benchmark claims must stay attached to their original source revision, hardware, workload, thresholds and known gaps. Consolidating repeated sections is not equivalent to deleting evidence: the prior committed source remains available.

## Limits and next step

The 82 initially unmatched documents received an explicit authored-versus-attribution disposition. Source matching and review edits are not proof of a line-by-line human verification of all 701 documents. Many benchmark and roadmap statements are historical; external course/video sources and certain upstream research material were unavailable to the prior reviewer. Do not silently convert unverified research conclusions into implemented engine features or treat old numerical results as current performance. The latest graphics qualification is scoped to the documented hardware and fixtures. Follow [current status](CURRENT_STATUS.md), [known limitations](KNOWN_FAILURES.md), [public benchmark evidence](PUBLIC_BENCHMARKS.md) and [the research index](../research/README.md) for active evidence. Continue claim-level review of historical and externally sourced material as evidence becomes available.
