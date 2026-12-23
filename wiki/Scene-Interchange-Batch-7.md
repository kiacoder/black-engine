# Black Asset Pipeline: Scene interchange Batch 7 - editor registry, provenance and reimport

2026-12-23 | Engine-only continuation of [Batch 6](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_06.md). [Production acceptance matrix](../docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md). This is an editor-facing CLI/API foundation, not a complete native editor GUI or universal format support.

## 1. Stable identity and revision contract

The reusable entry point is [tools/scene_asset_editor.py](../tools/scene_asset_editor.py). Import a named asset once and obtain a stable randomly generated asset UUID. Reimport does not change the UUID; the active revision refers to a canonical JSON SHA256 over original source, exact dependency receipts, conversion recipe evidence, tool fingerprints, and native cooked bytes. The stable UUID is not the cooked file hash. Cooked files are immutable by convention in a trusted, single-user, separate local registry; resolve checks byte count and hash. Native runtime consumes only the resolved .bgcache or .bchar and needs no source files or authoring application.

Each history record stores the relative source path, explicit route and trust policy, options, artifact hashes, dependency hashes, tool fingerprints, generation and active revision. History is capped at 32 revisions and 256 dependencies; path components are portable ASCII, ordinary files and directories only; symlinks, reparse points, hardlinks and overlapping source/registry trees are refused. No silent source rewrite or destructive overwrite. Identical current imports return unchanged, no generation increment. Reimport on stale inputs stages a new verified revision; rollback changes the active pointer to a previously validated immutable object, not the current authoring file.

### Dependency invalidation and editor overlays

- USD loose sibling layer and admitted texture dependency paths come from actual pinned SDK worker receipts, rehashed relative to the project. Closed USDZ treats its archive as the root dependency; no arbitrary outside asset lookup. A changed texture with an unchanged root invalidates the asset.
- Blender's currently qualified packed-only workflow records the original blend, host binary, source header/host accounting and bridge scripts. External project resources remain separate unsupported gates of the current route.
- Native Alembic records the archive and SDK-enabled CLI; strict mode retains the same explicit recipe on reimport.
- Tool identity includes selected executable bytes plus relevant scripts and lock pins; it is not the complete transitive shared-library/SDK installation fingerprint. Changed converter inputs and options must be separately reviewed.
- Character overlays have a cooked-SHA-bound .bedit path/fingerprint, distinct from stable asset UUID. This matches the existing native CharacterEditorSessionV1 and black_skin_preview fingerprint contract. A changed payload cannot reuse a wrong revision's editor overlay implicitly; unchanged bytes can retain the compatible namespace. Rollback restores the prior namespace, not a migration of arbitrary bone/mesh edits. The registry does not edit geometry or rig topology.

## 2. Transactional behavior

Cooperating writers take an OS advisory lock. Candidate output is staged on the registry filesystem and qualified via the existing bounded bridge or strict route and native playback, then the source and dependencies are revalidated before committing. Exclusive cooked-object publication and same-directory atomic metadata replacement are separate; an interruption may leave a complete unreferenced object or private stage, but not a partially published active record. No automatic garbage collection. On Windows directory fsync is unavailable; Linux attempts it. This is not a storage-system power-loss or hostile concurrent-writer guarantee.

Cancellation is cooperative and nonce-scoped. The bounded current conversion phase may finish before the parent observes a cancellation; publication is gated under the commit lock, so cancellation accepted before commit cannot change active metadata. The marker is not a parser kill switch or filesystem sandbox. Direct parser failures, cancellation, stale input during conversion, concurrent writer refusal and corrupted cooked payload are distinct tested outcomes. Only trusted local authoring is allowed by default with an explicit opt-in; strict Linux USD/ABC routes never silently fall back. Windows strict and strict full Blender loading remain unqualified.

## 3. Using the editor-facing workflow

Both source project and registry must be separate trees. Use the same explicit tool versions and paths on reimport.

```sh
python tools/scene_asset_editor.py --store ./registry import hotel-scene --project-root ./source --source scenes/main.usda --trusted-local-project --cache ./black_geometry_cache
python tools/scene_asset_editor.py --store ./registry status hotel-scene --project-root ./source --cache ./black_geometry_cache
python tools/scene_asset_editor.py --store ./registry reimport hotel-scene --project-root ./source --trusted-local-project --cache ./black_geometry_cache
python tools/scene_asset_editor.py --store ./registry history hotel-scene
python tools/scene_asset_editor.py --store ./registry resolve hotel-scene
python tools/scene_asset_editor.py --store ./registry rollback hotel-scene <revision-sha256>
python tools/scene_asset_editor.py --store ./registry cancel hotel-scene
```

For Blender, use --blender, --cook and --player instead of --cache; choose --mode animated or static on initial import. For self-contained USDZ or native Alembic on qualified Linux, request --strict-isolation at import. Reimport retains the original recipe. Windows uses .exe tool paths. Resolve returns the validated file and cooked SHA; for .bchar use its revision-specific overlay_path with black_skin_preview --asset <resolved-path> --editor <overlay-path>. CLI exits 0 on success, 2 on refusal and 3 when cancelled. Native display and full project/editor asset-browser integration are separate future work.

## 4. Local evidence

12/12 editor registry regression tests passed on Windows and WSL (actual cross-process writer exclusion, cancellation before commit, dependency mutation during conversion, commit failure and recovery, unsafe input, cooked/record integrity and overlay mapping).

Seven real scenarios on each system: five trusted workflows using actual OpenUSD 26.11/Pillow 13, Alembic 1.8.13 native CPU and exact Blender 5.3.0 source files. Two strict cases on WSL positively import and replay; on Windows both intentionally refuse with no active record. Five pairs of cooked hashes match across Windows and WSL. Every trusted sequence includes initial import, unchanged reimport, valid changed source/dependency, malformed source refusal, two retained revisions, rollback and forward activation, corrupt active payload refusal, restored old revision and native playback after source removal. For static and animated Blender, different payload overlay namespaces and restoration were checked.

| Actual source change | Initial cooked SHA prefix | Updated cooked SHA prefix |
|---|---|---|
| usd-layer | `7544313464ff` | `05b6629d2011` |
| usd-texture | `d7916a5646d4` | `a7328bbd5dab` |
| alembic | `8922bbb6694c` | `8a90966d2567` |
| blender | `401c5ca085d4` | `66c0e5cfef43` |
| blender-rig | `dc2cb05f741e` | `669261fa401f` |


See [machine-readable receipts](../docs/media/scene-interchange-batch7-results.json), [unit tests](../tests/scene_asset_editor_tests.py) and [real pipeline acceptance](../tests/scene_asset_editor_integration.py). Hosted CI includes portable editor unit tests and three real USD/Alembic cycles; external Blender and strict positive WSL are independently qualified on THINKCOCO, not downloaded or assumed in hosted CI. Prior Batch 6 rebuilt platform dependencies, and the Linux hosted capability diagnostic now names strict mode explicitly instead of dropping a missing rule.

### Actual native editor handoff and visual rollback

Resolved a Blender 5.3 animated multiskin .bchar and its revision-specific editor namespace, then used black_skin_preview with --editor, Vulkan and D3D12 PBR, CPU skin and three native capture checkpoints per backend. Reimport of the genuine multirig source produced different cooked bytes and different images. After deleting the temporary Blender source and rolling back, all six full PPM image hashes (three per backend) matched their respective original bit-for-bit. The actual native editor session receives the cooked SHA rather than the stable UUID; captures use the editor session path, not a separate fake renderer. This verifies the handoff and playback, not a new asset-browser GUI or arbitrary rig-edit migration.

[Native before/reimport/rollback comparison](../docs/media/scene-interchange-batch7-editor-rollback.jpg) and [reproducible native preview runner](../tests/scene_asset_editor_native_preview.py). Between APIs, 3/6 original/reimport checkpoints are exactly identical; remaining checkpoints have maximum channel difference 32 and the underlying native asset hashes remain identical. Exact rollback identity is measured separately per API.

## 5. Production boundary and next milestone

The declared bounded workflows have editor-facing stable identity and transactional reimport evidence, but BAP-F004/F005/F006 remain unchecked. Final qualification (Batch 8) must review the representative independent corpus, exact numeric and material oracles, failure/security and performance gates, supported platform/version matrix and CI. Full native asset-browser GUI, broad hostile-file containment, arbitrary USD/Blender/Alembic semantics and physical Linux GPU remain open. No universal production-ready promise from passing a fixed number of batches.

## Hosted qualification follow-up

On 2026-12-23 the dedicated scene interchange SDK workflow (MSVC, GCC, Clang), Windows build/CPU smoke and Linux CPU/Vulkan discovery all finished green for Batch 7 commit 3dff4b7. See [Batch 8 final qualification](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_08.md) for scope and outstanding blockers.
