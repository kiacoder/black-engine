# How big is Black Engine?

## 25 December audit checkpoint

The final f8fb86a staged guard measured 2,846 files, 122,950,705 tracked bytes, 2,830 unique blobs and 122,751,284 unique blob bytes, before the retrospective documentation update. This is not a network transfer or live Git pack size. 604 identity-reviewed payload paths and 20 large-path exceptions; current policy/limits remain the authority. [Audit retrospective](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md).

**Project history:** [Founding dates, development phases and evidence](BLACK_ENGINE_HISTORY.md) · [288-commit historical ledger](BLACK_ENGINE_COMMIT_LEDGER_2026-12-22.md).

Snapshot: **2026-12-20**, engine-only tree [`f69dedf`](https://github.com/kiacoder/black-engine/tree/f69dedfc5eb9b18802ad62dcfd4ae639737825ee), before this README refresh. The tree contains **2,315 tracked files**. **2,057** are text and account for **1,137,621 physical lines** (**1,120,908 nonblank**). The remaining **258** are binary or non-text files, such as compiled shaders and images. They are counted as files, not assigned a line count.

| Category | Text files | Physical lines | Nonblank lines |
| --- | ---: | ---: | ---: |
| Engine source, including shader source | 498 | 170,257 | 165,367 |
| Test and sample source | 194 | 52,910 | 51,420 |
| App, tooling, build and CI source | 454 | 34,273 | 33,076 |
| **Source subtotal, excluding generated shader headers** | **1,146** | **257,440** | **249,863** |
| Markdown documentation and wiki | 537 | 27,006 | 18,854 |
| Generated shader headers | 319 | 786,134 | 785,569 |
| Other tracked text | 55 | 67,041 | 66,622 |
| **All tracked text** | **2,057** | **1,137,621** | **1,120,908** |

## Reproduce the count

From a checkout containing the [counting tool](../tools/count_repository_lines.py), use Python 3 and Git:

```sh
python tools/count_repository_lines.py f69dedfc5eb9b18802ad62dcfd4ae639737825ee
python tools/count_repository_lines.py HEAD
```

The counter reads committed blobs, so untracked build folders, submodule contents, separately distributed games and local caches do not enter the count. It counts every tracked path, not unique blob IDs. It normalizes CRLF, LF and CR, counts whitespace-only lines as blank and counts an unterminated last line if present. It recognizes UTF-8 and BOM-marked UTF-16 text; non-text blobs are still reported as files.

- **Source** is an explicit suffix list plus CMakeLists.txt, grouped by directory. Physical and nonblank lines both include comments. This is not a language-aware code-only or authorship count. For the distinction between code, comments and blanks, see [cloc's definitions](https://github.com/AlDanial/cloc#what-cloc-counts).
- **Generated shader headers** are all tracked text under `engine/shaders/generated/`, including formatted data and repeated shader representations. They are kept separate from the source subtotal, not discarded from the full footprint.
- **Documentation** is repository-wide Markdown, including research notes and the wiki. Plain-text notes, extracted paper text, benchmark captures, catalogs, configuration and model data are included under other tracked text.
- The [240k milestone](BLACK_ENGINE_240K_MILESTONE.md) is a different snapshot with its original counting scope. Treat the [Hackatime badge](../README.md) as coding time rather than size.
