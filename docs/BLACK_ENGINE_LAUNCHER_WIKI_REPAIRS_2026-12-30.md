# Launcher portability and GitHub Wiki routing — 30 December 2026

## A7-REPO-02 — preview launchers

The current checkout reproduced the reported policy defects: play/remaster CMD and unified Python profiles forced NVIDIA, Project Horizon auto-discovery searched sibling/parent build directories, two legacy scripts paused on missing builds or child errors, and the interactive Project Horizon launcher detached without propagating the eventual process exit.

The repair preserves existing named profiles and feature settings while leaving BLACK_ENGINE_GPU to the caller, searching only checkout-local build outputs by default (explicit executable override remains supported), removing unattended pauses and returning the actual child exit status. The Python launcher likewise uses only local build candidates unless an executable is explicitly supplied.

[Unified launcher](../tools/launch_preview.py) · [Project Horizon CMD](../run-project-horizon-cumulus.cmd) · [launcher tests](../tests/test_launch_preview.py).

Local verification: eight Python launcher tests passed on Windows, including actual CMD calls with Python itself as a harmless executable stub, nonzero exit propagation and missing-build refusal without interaction. On WSL Linux the six platform-independent tests passed, with two Windows-only CMD checks explicitly skipped. Seven tool CLI contract tests passed on each OS. Native engine graphics were not launched by these tests. The actual Project Horizon launcher also reached the real CPU-only asset preflight and returned exit zero. The first shell wrapper could not resolve its ComSpec variable and did not run the launcher; the corrected explicit cmd.exe invocation passed. This is a local-verified repair pending hosted qualification.

## A7-DOCS-01 — GitHub Wiki link routing

The tracked wiki Markdown intentionally uses repository-relative links when browsed in the source tree. They must not be copied unchanged into GitHub's separate wiki repository. A read-only clone of the published wiki's HEAD 1461d2fc8ed6cb87a4eaa7efb84c4560d96ad02d verified 118 pages and 1,549 wiki/repository routes with zero unresolved file/page targets. This confirms the previous live routing remedy, rather than asserting a fresh live defect.

[Documentation checker](../tools/check_documentation.py) now supports an explicit, empty staging directory: `python tools/check_documentation.py --render-wiki <empty-directory>`. It converts flat wiki-page references to extensionless routes (README maps to Home), repository file/directory targets to canonical main-branch blob/tree URLs, and preserves fragments, code, comments and external links. `--check-wiki <local-wiki-checkout>` validates routes against source inventory and actual wiki pages. It does not verify external-site availability or anchor existence. Rendering never overwrites a live checkout. Generated pages: 117, 1,505 routed links, zero errors; the 118-page live wiki also includes its separately managed sidebar.

[Four documentation tests](../tests/check_documentation_tests.py) passed; CI now renders and checks the staging wiki on the integrity workflow. An initial CLI inventory check rejected an additional stdout print site; the final implementation retains one text-summary and one JSON result site without weakening the checker. The new repeatable route gate remains local-verified until hosted CI runs. The generated staging exactly matched 115 of 117 live pages (ignoring line endings); only the Black Echo and Native Level Editor pages were refreshed and published to the existing wiki at c235856a6d514ca284755285c5877a3dce0f364e. Final wiki route check: 118 pages, 1,553 routed links, zero issues. No other wiki page or sidebar changed, no whole-wiki overwrite or deletion.

## Hosted qualification

All nine push workflows passed on exact source e5f117412d4f18cfce1a7fa5f9a3f2df0ffb4e50: dependency review, integrity, Pages, Linux, CPU parser sanitizers, standalone physics, browser WASM, Windows and scene interchange. The local-only wording above records the earlier checkpoint. The two scoped records are now published verified.
