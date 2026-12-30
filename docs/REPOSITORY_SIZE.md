# How big is Black Engine?

## Measurement at 02bc48e — December 30, 2026

This snapshot counts the exact committed GPU qualification tree at 02bc48e, before the subsequent documentation review, including engine, apps, tests, tooling, documentation, wiki, research and model/evidence files. Each tracked Git blob is counted by path. No untracked game, local build, download, cache or Git history is counted. Repeat the script below on the publication commit.

**585,738 physical tracked text lines**, **346,998 code/test/tool lines**, **44,587 Markdown lines**, **2,968 tracked files**, and **125,992,753 tracked bytes (125.99 MB, 120.16 MiB)**. The line count includes comments, blank lines, serialized fixtures and repeated tracked paths; it is **not** a count of handwritten code or logically unique implementation lines. Binary files are counted as files/bytes, never as lines.

The measured tree contains 2,553 text files and 415 binary/non-UTF-8 files. The code subtotal excludes the generated-shader directory, named vendor directories and asset-fixture text. It is an explicit path/extension classification, not a proof of individual authorship.

| Mutually exclusive tracked category | Files | Physical lines |
| --- | ---: | ---: |
| Native runtime/app C/C++ and Win32 resources — engine/apps, excluding vendor/generated | 380 | 159,798 |
| Native GLSL/HLSL shader source — engine/apps, excluding generated | 250 | 56,612 |
| Other project code, tests, tooling and CMake (excluding asset fixtures) | 839 | 130,588 |
| **Project engineering code subtotal** | **1,469** | **346,998** |
| Markdown, excluding vendor directories | 697 | 44,322 |
| Tracked generated shader text and metadata | 98 | 27,851 |
| Vendored text under engine/third_party and engine/alembic_vendor | 11 | 39,939 |
| Other text in tests/assets (fixtures, generation scripts, etc.) | 143 | 24,526 |
| Other tracked text — JSON, model data, benchmark data, configuration, etc. | 135 | 102,102 |
| **Total tracked text** | **2,553** | **585,738** |
| Binary/non-UTF-8 paths | 415 | n/a |
| **Complete tracked tree** | **2,968** | **585,738** |

Of the engineering code subtotal, 216,410 lines are native runtime/app resources and shader source; 336,881 of the 346,998 code/test/tool lines are nonblank, still including comments. Including vendor Markdown files, there are **702 Markdown files / 44,587 physical lines**. The aggregate table keeps vendor Markdown in the vendor category so it is counted only once.

### Text lines and tracked bytes by repository area

| Path | All tracked files | Physical text lines | Tracked bytes |
| --- | ---: | ---: | ---: |
| .github/ | 20 | 1,869 | 100,955 |
| Root files | 33 | 2,384 | 166,964 |
| apps/ | 61 | 20,571 | 1,292,584 |
| assets/ | 2 | 7 | 597,812 |
| benchmarks/ | 1 | 49,411 | 1,039,818 |
| cmake/ | 12 | 820 | 52,213 |
| design/ | 3 | 122 | 161,867 |
| docs/ | 644 | 56,677 | 16,559,949 |
| engine/ | 912 | 263,878 | 27,567,680 |
| research/ | 102 | 19,339 | 63,353,094 |
| tests/ | 567 | 106,341 | 10,480,433 |
| tools/ | 494 | 56,563 | 3,421,662 |
| wiki/ | 117 | 7,756 | 1,197,722 |
| **Total** | **2,968** | **585,738** | **125,992,753** |

Directory totals include mixed text and binary bytes. Benchmark model data is not engine code. The source checkout alone does not include the full redistributed Project Horizon demo world. The previous December 25 measurement was 536,215 physical text lines, 304,874 code/test/tool lines, 40,719 Markdown lines, 2,848 files and 122,992,509 bytes.

## Portable engine and demo sizes (verified release)

Read the official local copy of the exact published [Project Horizon ZIP](https://github.com/kiacoder/black-engine/releases/tag/project-horizon-mountain-base-dev-20261225), independently checked its SHA-256 against the published checksum and inspected the ZIP's member sizes. This is measured archive data, not an estimate.

| Item | Exact bytes | Decimal MB |
| --- | ---: | ---: |
| Engine executable (portable Windows x64) | 20,498,944 | 20.50 |
| Entire released ZIP | 201,440,726 | 201.44 |
| Extracted files, sum across 120 archive members | 201,416,344 | 201.42 |
| 104 embedded GLB models together | 180,244,780 | 180.24 |

The package has 151 scene entities. The executable is only one part of the complete playable preview; the 20.50 MB number is **not** the complete install. This is a portable archive, not an installer; extracted member bytes omit filesystem allocation overhead, external system graphics drivers and typical build dependencies. ZIP overhead explains why the ZIP can be slightly larger than the extracted sum. Source build/output disk usage is separate and depends on generator, configuration and SDK. [Release verification, executable/ZIP hashes and provenance](PUBLIC_PREVIEW.md#availability-and-verification).

GitHub's repository metadata reported size **106,759 KiB** before this documentation refresh (25 December 2026). That is GitHub's repository metric, not the tracked-tree bytes, the portable ZIP, or measured network transfer size. The complete historical Git pack differs from the present tree. See [repository storage policy](REPOSITORY_STORAGE_POLICY.md).

## Reproduce the current measurement

The following Python 3 script reads committed Git blobs by tracked path. UTF-8 decodable, NUL-free blobs count as text. It counts LF delimiters (including CRLF as a single line) plus one for a nonempty unterminated final line. It uses no files from the untracked working directory and counts binary files/bytes without assigning LOC. Run from the repository root; set revision to "HEAD" for the current commit or another Git revision to compare snapshots.

```python
import collections
import subprocess
from pathlib import PurePosixPath

revision = "02bc48ed8bfcc0b99e207e1935d7f744e74ee4cf"
groups = collections.defaultdict(lambda: [0, 0, 0])
dirs = collections.defaultdict(lambda: [0, 0, 0])
rows = subprocess.check_output(["git", "ls-tree", "-r", "-z", revision])
cpp = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp"}
shader = {".frag", ".vert", ".comp", ".hlsl", ".glsl", ".geom", ".tesc", ".tese"}
code = cpp | shader | {".py", ".js", ".mjs", ".ts", ".tsx", ".ps1", ".cmd", ".bat", ".sh", ".cmake", ".rc"}
cache = {}
with subprocess.Popen(["git", "cat-file", "--batch"],
                      stdin=subprocess.PIPE, stdout=subprocess.PIPE) as blobs:
    for row in rows.split(b"\0"):
        if not row:
            continue
        meta, raw_path = row.split(b"\t", 1)
        mode, kind, oid = meta.split()
        if kind != b"blob":
            continue
        path = raw_path.decode("utf-8")
        if oid not in cache:
            blobs.stdin.write(oid + b"\n")
            blobs.stdin.flush()
            header = blobs.stdout.readline().split()
            assert header[:2] == [oid, b"blob"]
            size = int(header[2])
            data = blobs.stdout.read(size)
            assert len(data) == size and blobs.stdout.read(1) == b"\n"
            try:
                data.decode("utf-8")
                is_text = b"\0" not in data
            except UnicodeDecodeError:
                is_text = False
            lines = data.count(b"\n") + int(bool(data) and not data.endswith(b"\n")) if is_text else 0
            cache[oid] = size, is_text, lines
        size, is_text, lines = cache[oid]
        suffix = PurePosixPath(path).suffix.lower()
        prefix = path.startswith
        if not is_text:
            group = "binary"
        elif prefix(("engine/third_party/", "engine/alembic_vendor/")):
            group = "vendored_text"
        elif prefix("engine/shaders/generated/"):
            group = "generated_shader_text"
        elif suffix == ".md":
            group = "markdown"
        elif prefix(("engine/", "apps/")) and suffix in cpp | {".rc"}:
            group = "native_cpp_h"
        elif prefix(("engine/", "apps/")) and suffix in shader:
            group = "shader_source"
        elif (suffix in code or PurePosixPath(path).name == "CMakeLists.txt") and not prefix("tests/assets/"):
            group = "other_project_code"
        elif prefix("tests/assets/"):
            group = "fixture_text"
        else:
            group = "other_text"
        for record in (groups[group], dirs[path.split("/")[0] if "/" in path else "<root>"]):
            record[0] += 1
            record[1] += lines
            record[2] += size
    blobs.stdin.close()
    assert blobs.wait() == 0
for name, record in sorted(groups.items()):
    print(name, *record)
for name, record in sorted(dirs.items()):
    print(name, *record)
print("total", *(sum(record[i] for record in groups.values()) for i in range(3)))
```

The existing [historical counting tool](../tools/count_repository_lines.py) remains available for like-for-like comparison with previous documented milestones; it has different source grouping and accepts BOM-marked UTF-16. Both methodologies count physical text, not semantic code-only LOC. Use the same classifier for a trend analysis.

At the earlier 8cb72d9 snapshot the same classifier counted 579,434 text lines, 340,729 engineering lines, 44,552 Markdown lines in 701 files, and 2,967 tracked files / 126,196,952 bytes. The separately maintained historical counting tool counts 585,775 lines at 02bc48e using its different text decoder and classifier; do not combine the two series.

## Historical context — not comparable to handwritten LOC

At the December 20 snapshot [f69dedf](https://github.com/kiacoder/black-engine/tree/f69dedfc5eb9b18802ad62dcfd4ae639737825ee) the earlier tool counted 2,315 tracked files, 2,057 text files and **1,137,621** physical lines (1,120,908 nonblank). The then-tracked generated shader headers alone accounted for 786,134 lines; nonblank source subtotal under that earlier classification was 249,863. December 25 repository work removed 226 redundant Vulkan generated headers while retaining exact standalone SPIR-V files and deterministic generation. The line count dropping below the old million-line total is an intentional storage improvement, **not evidence of features being removed**.

At the final f8fb86a app source checkpoint the repository integrity tool counted 2,846 files and 122,950,705 tracked bytes; 604 identity-reviewed payload paths and 20 large-path exceptions. The new documentation snapshot updates tree measurements without raising storage caps. [Audit retrospective](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md) · [Storage policy](REPOSITORY_STORAGE_POLICY.md) · [Development history](BLACK_ENGINE_HISTORY.md) · [Immutable December 22 ledger](BLACK_ENGINE_COMMIT_LEDGER_2026-12-22.md).
