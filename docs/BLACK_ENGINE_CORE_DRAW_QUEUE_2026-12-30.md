# CORE 2D draw queue preparation - 30 December 2026

Audit A5-F-38; starting source c9dcc03e8e0be371a952c00b3b78f35388cbb9ab. [Queue](../engine/2d/render_queue2d.h) · [Scene collector](../engine/2d/scene_sprites2d.h) · [Tile collector](../engine/2d/tilemap2d.h) · [Reference game](../engine/2d/reference_game2d.h) · [Regression](../tests/2d/collection_tests.cpp).

Both preparation paths now test monotonic painter order before sorting. Ordered draws skip the sort; unsorted draws still use stable sorting, including equal layer/order across materials and clips. New prepare_consume transfers the owned draw vector without an element copy and is used for temporary scene, tile and overlay queues. Existing prepare remains non-destructive; invalid batch limits are rejected before consuming the one-shot queue. Once a consuming request is valid, the queue is emptied even if later batch allocation fails. Batch partition rules and limits are unchanged.

The collection regression exercises 257 draws each in monotonic and shuffled order, validates independent stable painter order, exact draw/batch parity, rejected-consumption transaction, empty consumption and queue reuse. Windows Release and Ubuntu WSL GCC 15.2 Release passed 14 scoped executables each, including the CPU raster and frame backend contracts (GPU adapter is a test double only). Focused collection: 570 checks on both; ASan/UBSan also passed 570 checks.

## Isolated CPU A/B

Baseline queue header from c9dcc03 versus current implementation, GCC 15.2 -O3, seven alternating process pairs. Each case prepared 16,384 draws 20 times; copying the initial fixture and final fingerprint calculation were outside the timed preparation interval.

| Input | Baseline median | New consuming median |
| --- | ---: | ---: |
| Monotonic | 27.5268 ms | 1.29642 ms |
| Shuffled | 24.8777 ms | 15.9199 ms |

The order and full-field fingerprints matched for every measured frame (monotonic 14132479108204614701; shuffled 15249400647750705760). Exact structural parity is independently covered by the regression; fingerprint parity is not a mathematical proof of all possible inputs. Isolated CPU preparation only, not whole-frame FPS or GPU timing. The ordered speedup depends on input order and one-shot ownership; unsorted still incurs the sorting cost. Other local builds were running. Hosted qualification pending.

## Hosted qualification

Exact pushed source 34ed2c68719c1e9358764f69edee51db6652d2f2 included 27d5bae unchanged. All eight hosted workflows passed: repository integrity 52834869089, WASM 52834869330, CPU parser sanitizers 52834868932, Windows 52834868931, scene interchange 52834868950, Pages 52834869082, Linux 52834868916 and standalone physics 52834869291. A5-F-38 is published verified for the scoped preparation path.
