# Black Engine crossed 240,000 lines

**Project history:** [Founding dates, development phases and evidence](BLACK_ENGINE_HISTORY.md) · [288-commit historical ledger](BLACK_ENGINE_COMMIT_LEDGER_2026-12-22.md).

Measured on 2026-12-19 against the tracked `main` tree at [`7f8f424`](https://github.com/kiacoder/black-engine/tree/7f8f424), not the evolving working directory. This is a snapshot of repository size, not an authorship count or a release feature list.

| Scope | Nonblank lines |
| --- | ---: |
| Native engine code | 57,426 |
| Shader source, including source embedded in headers | 104,291 |
| **Engine subtotal** | **161,717** |
| Tests | 44,873 |
| Tools | 28,633 |
| Apps, build and CI scripts, and other source | 6,349 |
| **Repository total** | **241,572** |

The count includes comment lines and uses Git-tracked source blobs. It skips blank lines, Markdown prose, binaries such as compiled shaders, generated directories, third-party libraries, untracked data, and standalone game projects. It counts source files as stored, not unique logical statements and not lines changed over time.

The [Hackatime badge](../README.md) shows **tracked coding time** for the linked Black Engine repository. It does not measure source lines or reconstruct time spent before tracking began.

## Reconcile the subtotals

57,426 native lines + 104,291 shader lines = 161,717 engine lines. Adding 44,873 test, 28,633 tool and 6,349 other lines gives 241,572. This checks the arithmetic only. The [later repository measurement](REPOSITORY_SIZE.md) uses physical lines and a different classifier, so subtracting the two totals would misstate growth.
