# CORE glTF Unicode metadata validation — 30 December 2026

Starting source: 7cd616658322973a7b61fefadaab2c4f10369e81. Audit record A10-ASSET-GLTF-01.

The shared JSON parser validated escaped Unicode but copied raw non-ASCII string bytes without checking the encoding. That allowed malformed text metadata in both .gltf and .glb imports. The repair validates raw UTF-8 scalar sequences, while preserving the exact bytes of valid text, the existing escaped Unicode handling, ASCII fast path, and transactional error reporting. Object names and values use the same parser. No external URI policy or asset interpretation was changed.

[Importer](../engine/gltf_import.cpp) · [Regression tests](../tests/gltf_import_tests.cpp).

A Windows Release pre-repair run reproduced 16 rejection assertions across both container entry points; subsequent cascading failures were caused by the intentionally shared sentinel being changed by the old parser. The final test isolates each destination and covers seven fixed malformed-encoding metadata cases in both key and value positions, across two container entry points (28 rejection assertions), plus raw and escaped multilingual positive cases. Final Windows named CTest receipt: 4/4 passed (static, motion, skin glTF and asset-parser negatives, no skips). Clean Ubuntu WSL GCC Release: glTF importer and parser-negative executables passed, including the existing eleven fixed invalid-format regressions.

The scoped repair is locally verified pending exact hosted CI. This is format-conformance and transactional validation evidence, not a claim of complete glTF conformance or general parser isolation.

### Hosted qualification

Exact cd509f78f928aa9af76021b9dd402026bd3cc76e passed seven hosted workflows (including Linux, parser sanitizers and scene interchange); Windows 52817863572 was cancelled, not passed. The intervening commit 2ab18bb38e22ebfd336e4f95f22ced10233ee871 changes only the 2D physics regression and public register, leaving the importer and its tests unchanged. All seven workflows passed on that descendant, including Windows 52818991501 (92/92) and parser sanitizers. The scoped record is now published verified.
