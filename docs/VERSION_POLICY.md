# Black Engine version and build identity

Black Engine is a development preview. The engine's declared project version is the `project(BlackEngine VERSION ...)` value in the top-level [CMakeLists.txt](../CMakeLists.txt), currently **0.1.0**. That is a build-system identity, not a claim that a general-purpose 0.1.0 release has shipped or that v1 acceptance gates have passed.

Use separate, explicitly labelled identities:

| Identity | Examples | Meaning |
| --- | --- | --- |
| Engine product version | CMake 0.1.0 | Authoritative declared engine version; change only for an intentional product-version decision. |
| Published preview / source tag | [project-horizon-mountain-base-dev-20261225](https://github.com/kiacoder/black-engine/releases/tag/project-horizon-mountain-base-dev-20261225) | Current named development prerelease, not an engine semantic version. The previously published renderer-foundations-v4-dev-20261201, alpine-pass-dev-20261208 and alpine-pass-dev2-20261208 records are historical retired releases and are not current downloads. |
| Demo / research checkpoint | Project Horizon v0.27, v0.32 | Project Horizon scene/demo revisions, not successive Black Engine product releases. |
| Subsystem / research milestone | BVG V58, H3.6B-010, interchange Batch 10 | Local milestone counters and experiments, not engine versions. |
| Format / contract version | .bchar v2 | Serialized data or contract revision, not the engine product version. |

For a reproducible source-build identity, record the declared project version together with the actual Git revision, source tag if applicable, and working-tree state:

```text
git rev-parse HEAD
git describe --tags --always --dirty
git status --short
```

A Git description is provenance, not a new product version. In an untagged checkout it may use a commit hash; a dirty or untracked working tree must be disclosed. For builds, also record the relevant configuration, platform and compiler. For packaged artifacts, record the precise tag or commit and checksum.

For current status documents, separate engine-wide claims from dated demo or subsystem evidence. Use the actual CMake version and a descriptive identity such as "Project Horizon checkpoint v0.32"; do not call historical checkpoint labels the latest engine version. Do not retrospectively rename published tags or historical reports. When a product release is intentionally approved, synchronize the CMake declaration, release notes, public version references and tag naming in the same change; release qualification remains governed by the [v1 release gates](BLACK_ENGINE_V1_RELEASE_GATES.md).

## Optional offline consumer compatibility (issue #19)

Black Engine's current **development-preview** C++ entry points are versioned by exact committed source, not a promised stable ABI. The public-use preview entry-point list includes the renderer, Scene, MeshData, math, RHI device/types, Black Echo mixer and Scene adapter headers. The compatibility tool conservatively fingerprints **all tracked engine headers** to account for transitive changes; matching fingerprints mean identical tracked header identities, not a successful consumer compile. Other implementation/research headers and undocumented internal structures are not stable interfaces. Runtime capability queries and independent CPU/GPU qualification remain necessary. No stable C ABI or cross-toolchain binary compatibility is promised by this first stage.

The free, standard-library [offline compatibility CLI](../tools/black_engine_compat.py) and [CMake guard](../cmake/BlackEngineCompatibility.cmake) are independent of BLACK-NEURO and any AI or device service. They never fetch, download, execute an artifact, replace an engine, or transmit telemetry. This is a staged implementation of [issue #19](https://github.com/kiacoder/black-engine/issues/19), not an automatic updater.

### Source revision and package manifest

From a repository with Git available, create a manifest for its exact local committed tree. Keep consumer metadata outside the engine checkout, so its existence does not make the checkout dirty. `--output` creates a new UTF-8 file and refuses to overwrite an existing one (including on Windows PowerShell).

```text
python tools/black_engine_compat.py source --repo . --output ../engine-source.json
python tools/black_engine_compat.py lock --manifest ../engine-source.json --output ../engine-source.lock.json
python tools/black_engine_compat.py check --lock ../engine-source.lock.json --candidate ../engine-source.json --source-root .
```

Source inspection uses committed local Git objects; it records whether the observed checkout is clean. For the actual source check, the candidate directory must be at the exact revision with a clean working tree. Dirty observations cannot be used to create locks. Use `--revision <local commit>` to inspect an earlier committed identity without changing HEAD; the historical observation is not proof of a clean build.

For an installed/package library set, record the **declared** actual compiler, target, configuration and runtime, and inventory every library matching the explicitly supplied leaf pattern in one artifact directory. The publisher must correctly associate that build with the source manifest. Artifact SHA-256 and exact sizes prove file integrity against the lock, not the truth of an arbitrary publisher's claims or ABI safety.

```text
python tools/black_engine_compat.py package --source-manifest ../engine-source.json --artifact-root build/Release --pattern "black_*.lib" --platform Windows --architecture x64 --compiler "MSVC 18" --configuration Release --runtime static --output ../engine-package.json
python tools/black_engine_compat.py lock --manifest ../engine-package.json --output ../engine-package.lock.json
python tools/black_engine_compat.py check --lock ../engine-package.lock.json --candidate ../engine-package.json --artifact-root build/Release
```

Linux archive consumers can choose `libblack_*.a`; other package layouts choose their actual, explicit leaf patterns. Empty, missing, extra or changed matching artifacts, changed build identity and duplicate metadata fields are refused. Installed artifact verification requires local files and a manifest, **not Git**. This initial tool does not produce an authenticated release signature or independently establish provenance of a build. Raw source archives without Git need a future source-file manifest extension; installed packages are supported by the artifact inventory above.

An optional `--capabilities <JSON file>` records publisher-declared evidence, e.g. `{"material_vertex_ranges_v1":{"status":"verified","evidence":"exact local qualification receipt"}}`. Unknown and unsupported remain distinct from verified. `check --require material_vertex_ranges_v1` refuses if the exact locked report lacks a verified status; consumers can explicitly choose their qualified fallback instead. The checker does not turn GPU features on or off.

### Configure/build check and rollback

After creating the consumer target, the optional module can enforce the same lock at configure time and before every build of the named target:

```cmake
include("/path/to/black-engine/cmake/BlackEngineCompatibility.cmake")
black_engine_verify_consumer_lock(
    LOCK "/path/to/engine-package.lock.json"
    CANDIDATE "/path/to/engine-package.json"
    ARTIFACT_ROOT "/path/to/locked/libraries"
    TARGET my_consumer)
```

For source builds, replace `ARTIFACT_ROOT` with `SOURCE_ROOT`. Supply `PYTHON` and `TOOL` explicitly when Python or the compatibility script is installed elsewhere. Without `TARGET`, configure-time/script-only checking remains available. A failed check blocks configuration/build and prints a machine-readable result; it never replaces the existing engine.

Keep old and candidate source, binary and manifest paths separate. Generate a new candidate manifest and lock only after examining its provenance and independently compiling/testing the consumer. To roll back, select the old paths and its unchanged lock, and rerun the guard. Do not edit the old lock or mix headers/libraries between candidate and old builds. Never infer compatibility from a successful checksum alone.

### Change classification and status codes

```text
python tools/black_engine_compat.py classify --repo . --before c1c5686 --after 70317a7
python tools/black_engine_compat.py classify --repo . --before 70317a7 --after 9a036f6
```

The first cited comparison is documentation/storage metadata only. The second changes RHI headers and requires a coherent preview rebuild; source API compatibility and binary ABI compatibility remain unknown until qualified. Internal runtime/build changes also require consumer requalification. Automatic classification is conservative: header changes require review to distinguish additive/breaking APIs, and serialized-format effects require explicit reviewed migration records. It does not assert these results automatically, or equate change classification with actual ABI compatibility.

All commands output JSON on stdout and diagnostics on stderr. Exit codes: **0** result or exact lock match, **1** refused/mismatched/unverified lock (including required capabilities), **2** invalid input or operational/metadata failure. An exact match does not assert source compile, ABI, or behavior. The first stage tests Windows and Linux source identity, platform-specific package inventories, duplicate/missing/extra/hash checks, unknown capability refusal, offline rollback, and the optional CMake configure/build guard. Other platforms and package layouts, upstream opt-in update checks, reviewed additive/breaking/serialized-format records, and migration policy are subsequent work; no automatic download/update is required or enabled.
