# GitHub security and code-quality review — 2026-12-28

Baseline: `efb1912163eda8f45ffe0e559c5cf57f439f7da1` (remote `main`). Authenticated GitHub API queries were paginated for open Dependabot and code-scanning alerts. Four open alerts were returned; no alerts were dismissed or marked false positive.

## Findings and disposition

| Alert | Finding | Disposition |
|---|---|---|
| [CodeQL #33](https://github.com/kiacoder/black-engine/security/code-scanning/33) | `cpp/integer-multiplication-cast-to-long`, test-only HZB oracle (`tests/black_mesh_hzb_tests.cpp`) | Corrected in this branch: widen before multiplication for every oracle buffer size and row offset. Compile-time regression covers a product beyond 32 bits. Await GitHub scanning of the branch / eventual merged revision; not claimed closed. |
| [Dependabot #44](https://github.com/kiacoder/black-engine/security/dependabot/44) | `tools/usd_bridge_requirements.txt`, Pillow 13.0.0 | Open; upstream release blocker. |
| [Dependabot #88](https://github.com/kiacoder/black-engine/security/dependabot/88) | `tools/requirements-gi.txt` (inherits `requirements.txt`), Pillow 13.0.0 | Open; same upstream release blocker. |
| [Dependabot #132](https://github.com/kiacoder/black-engine/security/dependabot/132) | `tools/requirements.txt`, Pillow 13.0.0 | Open; same upstream release blocker. |

## Pillow upstream blocker

[GHSA-rr9w-vmjp-9cg9 / CVE-2026-137940](https://github.com/advisories/GHSA-rr9w-vmjp-9cg9) is medium severity, affects Pillow through 13.0.0, and lists no first patched version. The official upstream [fix commit](https://github.com/python-pillow/Pillow/commit/f1d7ae17507a9131ee5f7599dd045a6ef4d40e08) exists, but `python -m pip index versions Pillow` returned 13.0.0 as the latest stable package on 2026-12-28. Do not downgrade, hide the dependency, or replace hash-pinned wheels with an unqualified source checkout just to close an alert.

A case-insensitive search of tracked Python/C/C++ source and workflow/config files for `ImageMath` and `_imagingmath` found no matches. The USD material decoder (`tools/usd_texture_material.py`) independently validates exact receipt bytes and accepts only bounded PNG/JPEG, single-frame L/RGB/RGBA (JPEG L/RGB), explicitly selecting its input format before conversion. The remaining optional BVG/GI tools retain their documented trusted-local-image restriction. These are reachability and existing mitigation observations, not proof that all untrusted image processing is safe. All three alerts remain open. Keep the exact version and verified wheel hashes until an official patched package is available; then update all requirement/pin checks, regenerate Windows/Linux wheel hashes, rerun USD and optional tool tests, and verify Dependabot's actual closure.

## Verification

- Grep of tracked source/config and the pinned USD decoder reviewed against the exact remote baseline.
- GCC 15.2.0, C++23 with `-O1 -Wall -Wextra -Wpedantic -Werror`: HZB test passed all 20 reported checks, including 110 odd-sized pyramids and 7,040 oracle queries; wide compile-time index assertion passed.
- Same test with AddressSanitizer and UndefinedBehaviorSanitizer (`-fsanitize=address,undefined -fno-sanitize-recover=all`): all 20 checks passed, no sanitizer findings.
- `git diff --check`: passed. Only test arithmetic and this review are changed; runtime renderer, editor, dependency manifests and security-dashboard states are untouched.
- Remote CI / CodeQL confirmation is pending branch publication; this local branch does not alter `main`.
