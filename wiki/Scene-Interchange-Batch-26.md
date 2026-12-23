# Scene interchange Batch 26 — full renderer linkage and strict worker lifecycle

2026-12-23 | Scope: engine integration and shared G-02/G-03/G-07 hardening. No source-format coverage downgrade.

## Windows renderer linkage regression

Batch 22 introduced two shared DQS helpers (`RigidDualQuaternionV1`, `AppendDqsHemisphereMaskV1`) called by the renderer's resident skin binding. The focused skin-target tests already linked the deformation library, masking the missing renderer dependency. The full Windows workflow at commit `44b5b4c723df49d662b0e3523a59460b5dd3ea4d` failed linking `black_engine_mountain.exe` with MSVC LNK2019/LNK1120. Linux workflow 51341800584 and scene SDK workflow 51341800569 passed; Windows workflow 51341800585 failed. This was an actual integration defect, not unsupported DQS.

The owning static library `black_renderer` now explicitly links `black_skin_deform` as a private CMake target dependency. CMake propagates the static link requirement to final consumers, including Mountain Preview; no manual symbol duplication, math changes, feature removals, or per-application workaround.

Locally rebuilt the entire set of targets specified in `.github/workflows/windows-build.yml`, with MSVC/Visual Studio 2026 18.12.2, Ninja, Release and static CRT in the existing Windows build. The link completed and the complete 40-test CI CPU expression passed, including `black_engine_mountain_terrain` (0.19s; total 5.52s). The static-CRT PE dependency audit found only platform imports and the externally required Vulkan loader; clean independent hardware has NOT been verified. Windows archive dependency tests 4/4, corpus manifest 1/1 (12 hashes), package archive tests 5/5, and independent headless package 13 assets all passed. These checks complement but do not substitute for the new exact-revision hosted results.

The full established Ubuntu WSL GCC Release CPU-only build also compiled every target and passed 42/42 CTest cases in 3.85 seconds (including platform and RHI selection). This is a CPU profile, not native Linux graphical hardware qualification.

## Strict Linux worker output monitoring

The supervisor formerly stopped periodic staged-output scanning as soon as stdout and stderr were both closed, even when the child process remained alive. It subsequently waited for process termination before scanning again. A parser could therefore exceed the staged-file budget and keep running until the timeout. The final scan still refused the output, but failed to enforce the intended prompt termination.

The monitor now continues until both log streams are drained and the child has exited. The same combined log cap, timeout, periodic staged tree validation, final scan, kill/wait and ready receipt are retained. The change is deliberately small; it does not change Landlock/seccomp rules, grants or vendor parsing. The staged byte cap remains a periodic measured bound, **not an OS disk quota**; transient writes, unlinked open files, same-user staging mutations and filesystem resource attacks are not comprehensively contained by this check.

Two synthetic canaries close both log descriptors: a harmless 12 KB staged output against a 10 KB limit followed by a delayed marker (must be terminated before writing the marker), and a valid worker that closes logs before completing a small staged file (must still succeed). The regression was first demonstrated against the pre-fix script in a separate temporary directory: test failed because the delayed marker was created. With the new implementation all nine isolation tests pass on both Ubuntu and Kali WSL2, kernel 6.18.33.1-microsoft-standard-WSL2, with strict capability required. Windows passed its two applicable checks with seven intentional strict-mode skips; Windows strict parsing is explicitly unavailable. The actual USD supervisor 9/9 cases and pinned native Alembic visibility worker 15 cases (14 refusals, one valid cache) passed on Ubuntu WSL; the reference cache SHA256 remains `8922bbb6694cbe8b7f9939121976f21e0828c22f1323aa181076367e5dc1d801`. The latter used the previously built Alembic 1.8.13 native CLI, exercising the new supervisor rather than claiming a new SDK build.

```text
# Windows: use .github/workflows/windows-build.yml target list and CTest regex
python tests/audit_windows_pe_dependencies_tests.py
python tests/interchange_corpus_manifest_tests.py
python tests/archive_character_package_tests.py
python tools/audit_windows_pe_dependencies.py <build>/black_skin_preview.exe --vulkan --require-static-crt
python tools/verify_headless_release.py --player <build>/black_character_player.exe --cook <build>/black_character_cook.exe
# Native Linux, with pinned SDK available:
BLACK_TEST_REQUIRE_STRICT=1 python3 tests/import_worker_isolation_tests.py
python3 tests/usd_worker_supervisor_tests.py
python3 tests/alembic_isolated_integration.py --cli <alembic-1.8.13-build>/black_geometry_cache --source tests/assets/interchange_alembic/visibility_sdk.abc --require-strict
```

[Structured evidence](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch26-results.json). The original failing Windows run is [51341800585](https://github.com/kiacoder/black-engine/actions/runs/51341800585).

## Remaining release boundaries

BAP-F004/F005/F006 remain unchecked. A qualified trusted Blender bridge is not a native .blend parser. A strict Linux worker is not Windows isolation or a comprehensive hostile-input sandbox; strict Blender host startup, full semantic breadth, independent physical Linux GPU runs, broader real corpus, independent clean-machine deployment and exact new hosted CI must be evaluated separately. Prior limited-profile qualification is retained, not relabeled universal production readiness.

## Scene interchange Batches 28–29 (2026-12-23)

Real native cache and character latency profiling adds bounded 100–2000 iteration modes, 30 warmup frames, measured CPU stage/pose/render/deform wall times and serial-matched renderer GPU Frame-scope p50/p99/max. Fixed missed GPU samples by draining every completed timestamp, requiring exact sample coverage; separates retained static playback from explicitly forced restaging. 31/31 Windows and 11/11 WSL functional qualification, 20 total 180-frame Windows native Vulkan/D3D12 timing runs with complete 3,600 GPU observations, plus 4 post-hardening native 100-frame checks and 42/42 matching prior capture images. Warehouse Blender resident GPU skin CPU-wall p50 0.779 ms Vulkan / 0.572 ms D3D12 versus CPU skin 10.592 / 10.556 ms. G-05 gains bounded real timing evidence, not displayed FPS, peak process memory or broad target budgets. Batch 26–27 exact hosted CI all green; BAP-F004/F005/F006 remain open for broader semantics, real isolation, independent clean machine and physical Linux graphics. [Batch 28](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_28.md) | [Batch 29](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_29.md).
