# Geometry cache sampling bounds audit - 31 December 2026

Audit A4-F-09; starting main 2cd370b1fd2aad9e76683c0da2c511580d85742a. [Implementation](../engine/geometry_cache.cpp) · [Regression](../tests/geometry_cache_tests.cpp).

The reported empty-sample access was not reproduced as a current reachable defect: both eager and streaming loaders already reject a zero frame count, append at least one validated frame before publishing, and preserve the preceding source on failure. The default or moved-from source has no implementation. The two time-based sampling APIs now additionally reject an empty sample vector before inspecting the first or last sample, preserving the error path and output transactionality. No format, validation-budget, cache semantics or valid sampling behavior changed.

The source lifecycle regression checks default and moved-from sources, missing-file load rejection, eager and streaming one-frame caches, failed replacement preserving the previous source, and exact authored sampling and unchanged output/mode on rejected sampling. Existing geometry cache regressions also ran. Native Windows CPU-only geometry_cache CTest 1/1 passed (correct checkout), and freshly configured WSL Ubuntu GCC 15.2 Release geometry_cache CTest 1/1 passed. The initial PowerShell edit attempt failed before writing due to a command alias; the first WSL configuration attempt failed due to shell quoting; corrected invocations passed. No independent sanitizer or physical GPU qualification is claimed. Hosted qualification completed (see below).

Treat as defensive guard for an existing invariant, not evidence of a previously reachable crash.

## Hosted qualification and reconciliation

Exact published main 438a1627112abfbb2c88aebf7dab3c6a5755a6df: all eight push workflows succeeded, checked 2026-12-31 03:00 Tehran. Repository integrity 52856846958; Pages 52856846833; standalone CPU physics 52856846842; WASM 52856846839; Linux CPU research 52856846816; CPU parser sanitizers 52856846860; Windows CPU smoke 52856846779; scene interchange SDK/cache 52856846893. No physical GPU qualification is implied. The audit row is historical/disputed, not a new confirmed runtime bug fix; the explicit guard is published and verified.
