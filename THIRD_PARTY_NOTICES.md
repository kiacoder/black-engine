# Third-party notices and native vendor inventory

Black Engine original code is [0BSD](LICENSE). The following independently licensed sources are included in this repository. Their upstream licenses and applicable redistribution conditions are not replaced by 0BSD.

| Component | Exact pinned version | Terms | Integration and modification status |
| --- | --- | --- | --- |
| ufbx | 0.23.1 | [MIT option](engine/third_party/ufbx/LICENSE) | Unmodified ufbx.c/ufbx.h; default statically linked FBX adapter. [Provenance](engine/third_party/ufbx/README.md). |
| libjpeg-turbo | 3.2.2 | [IJG and Modified BSD-3-Clause](engine/third_party/libjpeg-turbo/LICENSE.md); [IJG README](engine/third_party/libjpeg-turbo/README.ijg) | Unmodified upstream archive; default static TurboJPEG decoder. [Provenance](engine/third_party/libjpeg-turbo/README.md). |
| Alembic | 1.8.13 | [BSD-3-Clause](engine/alembic_vendor/ALEMBIC-LICENSE.txt) | Unmodified upstream archive; optional bounded native Ogawa importer, disabled by default. [Provenance](engine/alembic_vendor/README.md). |
| Imath | 3.1.12 | [BSD-3-Clause](engine/alembic_vendor/IMATH-LICENSE.md) | Unmodified upstream archive; optional Alembic dependency. [Provenance](engine/alembic_vendor/README.md). |

All six native source/archive/ufbx-license file hashes are checked at main asset-import configure time; run cmake -P cmake/VerifyBlackVendoredSources.cmake independently offline. The archive builds also pin SHA256 in ExternalProject URL_HASH. A prebuilt exact-version Alembic/Imath prefix is a separate trust boundary: the binary contents are not covered by the vendored-source hashes. Check source origin and licenses before redistributing externally built binaries.

The [CycloneDX inventory](third-party-native.cdx.json) covers these four native vendored code components and their file hashes. It is the native source inventory, not an assertion that every component is linked into each artifact or an exhaustive binary SBOM for OS/driver/toolchain components. Character and scene package builders include the inventory and applicable notices; package manifests hash these files. The independent Crate Lab references Jolt/Bullet external checkouts; Python/DCC authoring dependencies and separately distributed BVG tooling are outside this native scope. Their own build/requirements documentation remains authoritative. Fixture/assets attribution is recorded independently. GitHub Actions Dependabot checks workflow references weekly; it does not update opaque CMake tarballs. Vendor updates require reviewing upstream provenance, license, checksums, security changes and qualification, and synchronizing the inventory and build pins.
