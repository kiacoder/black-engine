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
