# Pinned native Alembic SDK

Unmodified offline source archives with exact upstream license texts:

- Alembic 1.8.13 (BSD 3-Clause), released 2026-12-12: https://github.com/alembic/alembic/releases/tag/1.8.13
  - Tag resolves to commit `2bcc4e59d5ca66c41badad7713786c79dc030d4e`.
  - Source: https://codeload.github.com/alembic/alembic/tar.gz/refs/tags/1.8.13
  - SHA256 `cbef011ec3db5f5a003bde073660a34f245178a235d2c459d1bc302c1553eea7`; 936,570 bytes.
  - Repeated tag downloads matched byte-for-byte; an independent commit-addressed
    source archive matched all 869 relative paths/file hashes after removing only
    the archive's top-level directory name. Commit archive SHA256
    `ed11fee7d5af88cc05de3ce3b09b268abdeabfec19ad8447ad44a50c352d7eaf`.
  - Exact upstream license SHA256 `f432074fd6b2408c2e696cf0dc697b4e5efb71c093bb9acdd4dfec4d492b35f9`.
    The upstream release adds the SPDX line and removes obsolete bundled Boost
    notices; the checked-in license is the new upstream text, not a local edit.
- Imath 3.1.12: https://codeload.github.com/AcademySoftwareFoundation/Imath/tar.gz/refs/tags/v3.1.12
  (SHA256 `8a1bc258f3149b5729c2f4f8ffd337c0e57f09096e4ba9784329f40c4a9035da`).
  The pinned 3.1.x ABI and C++ library profile are retained. The official
  [Imath security advisories](https://github.com/AcademySoftwareFoundation/Imath/security/advisories)
  list none published as checked 2026-12-22; newer 3.2.x release notes describe
  build/installation and general correctness changes, not a demonstrated
  required fix for this bounded importer profile. This is not a security guarantee.

Why upgrade: the Alembic 1.8.13 upstream release hardens buffer allocation
size checks, Ogawa dimension validation, and several camera/curve schema
boundaries. It is an upstream version upgrade, not a local patch or claim of
parser sandboxing. The engine's supported schema profile remains Ogawa mesh
caches only; SDK capability does not automatically make additional schemas
supported. HDF5, Python bindings and upstream executables remain disabled.

ExternalProject verifies both SHA256 pins, builds static Release libraries under
the versioned build-tree path `black-alembic-sdk-1.8.13/install` with no network
calls or system installs. Optional `BLACK_ENGINE_ALEMBIC_PREFIX` accepts
matching **exact-version** prebuilt SDKs. MSVC bundled SDK uses matching
Release CRT; supply a matching prebuilt prefix for Debug.

## Local upgrade qualification (2026-12-22)

Fresh isolated Release CPU builds on Windows MSVC 19.44 and WSL GCC 15.2
passed all four CTest groups (`alembic_import`, `geometry_cache`,
`character_cook`, `asset_import_interchange`); the WSL build also used
`-Wall -Wextra -Wpedantic -Werror`. Both CMake configurations reported actual
Alembic version 1.8.13 and Imath version 3.1.12. An independent minimal
consumer of the explicit prebuilt path compiled against the new SDK header
version and queried the linked library's actual short version; both returned
1.8.13, and both rejected a 1.8.9 prebuilt prefix at configure time.

All six real native CLI `.abc` conversions below preserved the old cooked
SHA256 byte-for-byte across Windows and WSL, with source-free eager/streaming
playback matching. The three Blender 5.3 DCC archive-oracle checks report
maximum error 0.0000002921 m positions, 0.0000001238 normals and
0.0000000299 UV; the documented exporter hidden-frame timing discrepancy
was not reinterpreted or silently corrected.

| Source fixture | Preserved cooked SHA256 |
| --- | --- |
| Blender animated quad | `f8d07a94ef7a8ba8b5f7a6ccba78305770bc9d25de75d647a40f04f326c86b1c` |
| Blender concave facesets | `8a90966d2567d1c47fd7ba851a8b0425e9a822c415135ec73d1738638df51c37` |
| SDK authored visibility | `8922bbb6694cbe8b7f9939121976f21e0828c22f1323aa181076367e5dc1d801` |
| Blender 5.3 affine | `bca87c4655e2efff8e3b858a43d4db379fcad124595dd8aa2993a1988405148d` |
| Blender 5.3 partial visibility | `cd61475406ba05d9dcc1e05bd1f5be92b64d2b8019b279a4879c6b6deb722e7b` |
| Blender 5.3 empty visibility | `d89d6cf4b04f668b664a4c28fd7ab2540eeadec7bacb63f35ca4ecc767ebf6fd` |

The actual deterministic malformed CLI regression on each platform ran all
15 cases: 14 clean refusals and one valid changed archive yielding a source-free
playable output; all 15 overwrite attempts preserved the previously valid
digest. No crash/time-out occurred. These are bounded regression results,
not universal security guarantees.

From the repository root, an Alembic-enabled CPU build can reproduce the
tests with the actual CLI (append `.exe` on Windows):

```sh
cmake -S . -B scene-sdk-build -DCMAKE_BUILD_TYPE=Release -DBLACK_ENGINE_CPU_ONLY=ON -DBUILD_TESTING=ON -DBLACK_ENGINE_ENABLE_ALEMBIC=ON
cmake --build scene-sdk-build --parallel 2 --target black_geometry_cache_cli alembic_import_tests geometry_cache_tests character_cook_tests asset_import_tests
ctest --test-dir scene-sdk-build -R '^(alembic_import|geometry_cache|character_cook|asset_import_interchange)$' --output-on-failure --no-tests=error
python tests/alembic_cli_malformed.py --cli scene-sdk-build/black_geometry_cache --source tests/assets/interchange_alembic/visibility_sdk.abc
python tests/assets/interchange_alembic/blender53_visibility/validate.py --cache scene-sdk-build/black_geometry_cache --streaming
```
