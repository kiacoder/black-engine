# Editor lifetime-bound command observations — 30 December 2026

[Issue #16](https://github.com/kiacoder/black-engine/issues/16) is a cross-project engineering evaluation, not a confirmed engine vulnerability or defect report. The issue's described reference revision is 87842e0. No transferable source license was established; this is an independent implementation in Black Engine, not copied BLACK-NEURO code.

## Existing mechanisms and gap

- `Scene::IdentityV1()` already identifies a revision domain independently of object storage address; copy/move/replacement renews the identity. `Scene::Revision()` tracks authored changes; generation-checked `EntityHandle` identifies live slots. No parallel scene identity or entity UUID system is needed for owner-thread process-local editor commands.
- Existing transform snapshots, entity history, viewport frame stamps and background load/save publication already validate scene revisions, identity and exact state. Preserve these paths rather than introduce a second undo stack or replace their semantics.
- Delayed file pickers, modal confirmation/tag dialogs, project/recovery manager rows and asset browser import callbacks previously could return to a changed live editor. A scene identity alone cannot distinguish two editor controllers referencing the same scene at the same revision.

## Engine API and integration

[EditorCommandOwnerV1 / EditorCommandObservationV1](../apps/engine/scene_editor_command_provenance.h) combines a private process-local owner lifetime token with the existing scene identity/revision, metadata/project/document revisions, the interaction revision for entity-specific commands and the exact optional entity handle. The owner retains one immutable token; observations hold a weak control-block identity, never a controller pointer or owning reference. Destroying the owner expires its observations even if another owner is constructed at the same address. Missing, expired, foreign, stale, and invalid-target outcomes are explicit. If token allocation fails, delayed commands fail closed.

[SceneEditorWindow](../apps/engine/scene_editor_win.h) exposes `ObserveCommand`, `AcceptCommand` and `ImportObservedPortableAsset`. Observe before any modal/reentrant boundary; revalidate after it and immediately before mutation. The last API advances a repeatable import's observation only after that import succeeds and only within the same owner/scene. Scene-wide actions do not depend on transient viewport focus or selection; entity-specific actions also validate interaction revision. Normal synchronous edits, their history and existing background save/load behavior remain unchanged.

Guards cover close confirmation, Save As (including semantic/portable), Open before/after discard confirmation, the tag popup/draft, project manager stale rows, recovery open/delete and current/external project asset-browser imports. Recovery dialogs copy the selected path before confirmation; post-confirmation checks also reject changed selection, recovery directory or a newly active recovery slot before deleting, while retaining the existing exact-byte deletion guard.

## Verification

The full [portable editor regression](../tests/scene_editor_gizmo_tests.cpp) passed 18,131 checks in MSVC Release, GCC Release and GCC ASan/UBSan with leak detection (manual link against portable CMake libraries because the CPU-only preset does not register this editor target; its first target lookup was unavailable, followed by successful manual Release and instrumented builds). Tests cover two controllers with the same scene/revision, old weak observations after same-storage reconstruction, missing/foreign/expired/stale/wrong entity, metadata/project/interaction/document changes, scene identity renewal, slot generation reuse, simulated dialog reentrancy, replay and unchanged world/history on refusal.

The four Windows editor CTests passed (4/4). The native entry-point probe in [main.cpp](../apps/engine/main.cpp), run as `black_engine.exe --no-dialog --verify-editor`, passed with exit 0 and the EDITOR_COMMAND_PROVENANCE PASS marker. It exercises the actual project manager/asset browser controls and production close-confirmation path with an injected reentrant callback. It checks refusal after a changed revision even when visible project content is restored, and refusal of old import observations without adding world objects or undo history. This is a deterministic UI-owner-thread test, not physical mouse/keyboard automation. The broader native control, project, recovery and save/load checks also passed. An initial probe invocation with an unsupported positional backend argument exited 2 before testing; the corrected invocation passed. Existing MSBuild temporary-directory/shared-intermediate and compiler warnings did not prevent successful build/test.

Hosted qualification: all five exact push workflows passed on e78c063; GitHub #16 was closed as completed with the implementation API and test evidence. Cross-project integration itself is not claimed.

## Limits

The token is not a security boundary, persistent identity, network authorization, thread safety or a capability to dereference a destroyed controller. Live scenes, observations, dialog controllers and command application must be used on their owning UI thread; the controller object must survive its executing call stack. Existing modal dialogs own their stack/controller lifetime. The native renderer and GPU are unchanged; no performance claim or remote command transport is included. This does not claim that all external or future MCP command endpoints have been implemented.
