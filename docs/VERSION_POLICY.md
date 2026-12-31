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

Black Engine's current **development-preview** C++ entry points are versioned by exact committed source, not a promised stable ABI. The public-use preview entry-point list includes the renderer, Scene, MeshData, math, RHI device/types, Black Echo mixer and Scene adapter headers, and optional [Black Intelligence](BLACK_INTELLIGENCE.md) typed API. A header entry does not establish enabled package capability; a consumer must independently verify the opt-in build and grants. The second Black Intelligence preview stage extends the typed proposal and diagnostic structs and adds APIs; use a coherent matching header/library rebuild, not a stable binary ABI assumption. The compatibility tool conservatively fingerprints **all tracked engine headers** to account for transitive changes; matching fingerprints mean identical tracked header identities, not a successful consumer compile. Other implementation/research headers and undocumented internal structures are not stable interfaces. Runtime capability queries and independent CPU/GPU qualification remain necessary. No stable C ABI or cross-toolchain binary compatibility is promised by this first stage.

The free, standard-library [offline compatibility CLI](../tools/black_engine_compat.py) and [CMake guard](../cmake/BlackEngineCompatibility.cmake) are independent of BLACK-NEURO and any AI or device service. Offline commands never access the network, download or execute an artifact, replace an engine, or transmit telemetry. Only the explicit upstream metadata command described below can contact the official GitHub upstream. This is a staged implementation of [issue #19](https://github.com/kiacoder/black-engine/issues/19), not an automatic updater.

### Source revision and package manifest

From a repository with Git available, create a manifest for its exact local committed tree. Keep consumer metadata outside the engine checkout, so its existence does not make the checkout dirty. `--output` creates a new UTF-8 file and refuses to overwrite an existing one (including on Windows PowerShell).

```text
python tools/black_engine_compat.py source --repo . --output ../engine-source.json
python tools/black_engine_compat.py lock --manifest ../engine-source.json --output ../engine-source.lock.json
python tools/black_engine_compat.py check --lock ../engine-source.lock.json --candidate ../engine-source.json --source-root .
```

Source inspection uses committed local Git objects; it records whether the observed checkout is clean. For the actual source check, the candidate directory must be at the exact revision with a clean working tree. Checkout cleanliness compares Git-normalized working content, staged changes and untracked files separately; a stale Windows/WSL status caused by line-ending/stat churn is not treated as a content change. Any actual tracked, staged or untracked change is still refused. Dirty observations cannot be used to create locks. Use `--revision <local commit>` to inspect an earlier committed identity without changing HEAD; the historical observation is not proof of a clean build.

For an installed/package library set, record the **declared** actual compiler, target, configuration and runtime, and inventory every library matching the explicitly supplied leaf pattern in one artifact directory. The publisher must correctly associate that build with the source manifest. Artifact SHA-256 and exact sizes prove file integrity against the lock, not the truth of an arbitrary publisher's claims or ABI safety.

```text
python tools/black_engine_compat.py package --source-manifest ../engine-source.json --artifact-root build/Release --pattern "black_*.lib" --platform Windows --architecture x64 --compiler "MSVC 18" --configuration Release --runtime static --output ../engine-package.json
python tools/black_engine_compat.py lock --manifest ../engine-package.json --output ../engine-package.lock.json
python tools/black_engine_compat.py check --lock ../engine-package.lock.json --candidate ../engine-package.json --artifact-root build/Release
```

Linux archive consumers can choose `libblack_*.a`; other package layouts choose their actual, explicit leaf patterns. Empty, missing, extra or changed matching artifacts, changed build identity and duplicate metadata fields are refused. Installed artifact verification requires local files and a manifest, **not Git**. This initial tool does not produce an authenticated release signature or independently establish provenance of a build. For an extracted source archive without Git, use the committed source manifest supplied by its publisher and record an exact recursive inventory of regular files. Its own manifest and lock must remain outside the checked archive root:

```text
python tools/black_engine_compat.py archive --source-manifest ../engine-source.json --source-root /path/to/extracted-source --output ../engine-archive.json
python tools/black_engine_compat.py lock --manifest ../engine-archive.json --output ../engine-archive.lock.json
python tools/black_engine_compat.py check --lock ../engine-archive.lock.json --candidate ../engine-archive.json --source-root /path/to/extracted-source
```

This works without Git in the extracted source tree; no archive expansion, remote download, symlinks/junctions, Git metadata, path traversal, case-colliding paths or special files are allowed. The inventory is bounded to 50,000 entries and 8 GiB. Keep the unpacked source immutable while verifying. Like package checks, this verifies the exact locked file set and hashes, not the publisher's claim that those files originated from the declared revision.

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

The first cited comparison is documentation/storage metadata only. The second changes RHI headers and requires a coherent preview rebuild; source API compatibility and binary ABI compatibility remain unknown until qualified. Internal runtime/build changes also require consumer requalification. Automatic classification is conservative: header changes require review to distinguish additive/breaking APIs, and serialized-format effects require explicit reviewed migration records. It does not assert these results automatically, or equate change classification with actual ABI compatibility. Reviewers can separately publish exact-revision/tree-scoped declarations with evidence and migration guidance. Unknown remains the default; breaking declarations require migration guidance, and any non-unknown declaration requires evidence. The classification report preserves both its conservative observations and the reviewer declaration rather than overriding the exact lock:

```text
python tools/black_engine_compat.py review-change --before-manifest ../old-source.json --after-manifest ../candidate-source.json --binary-abi rebuild-required --evidence "Reviewed matching header and library requirements" --output ../change.json
python tools/black_engine_compat.py classify --repo . --before <old-commit> --after <candidate-commit> --review-file ../change.json
```

Review classes separately cover source API (unchanged/additive/breaking/unknown), binary ABI (unchanged/rebuild-required/breaking/unknown), serialized formats (unchanged/backward-compatible/breaking/unknown) and behavior (compatible/breaking/unknown). The tool verifies record identity and required evidence text; it does not independently certify the referenced test results.

### Explicit optional upstream metadata check

```text
python tools/black_engine_compat.py upstream --revision <exact-local-commit> --allow-network
```

Only this explicitly opted-in command performs a bounded HTTPS metadata request to the fixed official Black Engine GitHub main-commit endpoint. It refuses redirects, does not send credentials, never fetches engine source or binaries, never changes a lock or package, and reports only same/different revision with compatibility unknown. A different head is not necessarily a descendant or compatible update. Review, build and qualify a candidate separately, then deliberately switch consumer paths. An offline user never needs this command.

All commands output JSON on stdout and diagnostics on stderr. Exit codes: **0** result or exact lock match, **1** refused/mismatched/unverified lock (including required capabilities), **2** invalid input or operational/metadata failure. An exact match does not assert source compile, ABI, or behavior. The first stage tests Windows and Linux source identity, platform-specific package inventories, duplicate/missing/extra/hash checks, unknown capability refusal, offline rollback, and the optional CMake configure/build guard. Exact 4dbd14753a54af4343822fc1dbaaff23fafe40d1 passed both hosted compatibility jobs (Linux 164059164502 and Windows 164059165017, workflow 52986786421, 11/11 each). The second-stage local suite passed 16/16 on Windows and Ubuntu, including extracted archive integrity without Git, exact review-record identity and required migration evidence, opt-in mocked upstream metadata, and a real isolated C++ consumer compiled against a baseline and additive virtual-method header on both platforms. This one fixture qualifies source compilation only, not binary ABI. A separate explicit live upstream comparison returned the exact same 4dbd14753a54af4343822fc1dbaaff23fafe40d1 revision, downloaded no engine and changed no files. A real shared Windows/WSL checkout then exposed stale status despite zero working-content, staged and untracked differences. The content-based cleanliness follow-up adds a regression for all three dirty categories. An initial complete working-diff listing exceeded the 30-second process timeout on WSL; the corrected bounded quiet diff checks staged and untracked changes first and stops at the first actual working-content difference, with optional Git index locks disabled on every read-only Git command. The timed-out initial attempt left a stale empty index lock; it was removed after confirming no active Git process. The combined final local suite passed 17/17 on Windows and Ubuntu. Exact 7baac40dce672f74d3224189783d63f2d45b441e passed both hosted compatibility jobs (Ubuntu 164068918020 and Windows 164068918355, workflow 52989705353, 17/17 each) and all eight triggered workflows after retry (Pages 52989803879, integrity 52989705323, compatibility 52989705353, parsers 52989705368, CodeQL 52989704332, Windows 52989705340, interchange 52989705374, Linux 52989705313). Linux attempt 1 GCC timed out at the 15-minute job limit following dependency setup, before build/tests; Clang passed. Exact attempt 2 GCC job 164077426077 passed, including 32/32 required core tests, no skips; Clang 164077428584 also successful. No failure is reclassified as an original pass. The subsequent source-to-atlas and decoded-page admission add preview header functions and optional expected-atlas runtime metadata and require matching rebuilt headers/libraries; no binary ABI claim. Other platforms and package layouts still need independent qualification; reviewer-declared change records and opt-in upstream metadata comparison are staged, not substitutes for intentional release migration documentation or real consumer compile/runtime tests. No automatic download/update is required or enabled.
