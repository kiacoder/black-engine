# APP tower: eight published scoped repairs — 30 December 2026

These eight findings were still labelled local-verified after the initial December 28 engineering work. The relevant code was subsequently published through `6e79b35` and included in main `02bc48e`. The [exact Windows gate](https://github.com/kiacoder/black-engine/actions/runs/52742205756) passed 91/91 CTests, including the grounding, process diagnostics, crash diagnostics and editor gizmo suites; all ten exact push workflows passed. The applicable preview/diagnostic/manifest/terrain sources and tests were unchanged from 02bc48e through e78c063. The editor source advanced separately and the current native probe verified its behavior.

Current-source MSVC Release rerun at e78c063: 7/7 CTests (four editor tests, project_horizon_grounding, process_diagnostics, crash_diagnostics); native `--no-dialog --verify-editor` exit 0, including DPI and nested hierarchy/undo/save/reopen. The previous native and software graphics qualifications are described in the [dated editor guide](BLACK_ENGINE_EDITOR.md).

| Record | Verified scope | Limits retained |
| --- | --- | --- |
| A7-CPU-03 | Four caption updates per 1,000 ticks, duplicate suppression and bounded frame wait; preview policy passed. | No measured renderer-wide FPS or DWM/UIA performance claim. |
| A7-CPU-05 | Bounded decimal/range parsing; native CLI boundary evidence and grounding parser checks. | Does not establish correctness of every arbitrary CLI tool. |
| A7-CPU-06 | PerMonitorV2/v6 manifest, native dock/control scale 100/125/150/200%, exact restoration; actual 168 DPI. | No complete physical cross-monitor/hardware matrix. |
| A8-EDIT-HIER-01 | Nested native hierarchy, protect parent with child, grouped movement/undo, parent relationship restore and saved project reopen. | Broader authoring/interchange qualification remains separate. |
| A9-DEEP-022 | Shared finite camera/lighting header validation; invalid field cases in grounding tests. | Camera metadata is not a full player-camera authoring implementation. |
| A9-DEEP-023 | Finite terrain input, checked narrowing, bounded grid including elongated terrain; grounding regression passed. | No universal terrain or arbitrary invalid asset qualification. |
| A9-DEEP-026 | PDH discovery cadence, 32 rapid samples with one discovery; Windows RAM and counter schema verified. | No physical GPU counter was available in this test; no FPS claim. |
| A9-DEEP-028 | Real 438-character private fixed-drive diagnostic directory, reparse refusal and normal log creation/teardown. | Remote/removable/reparse paths intentionally remain rejected; no actual crash/dump induced. |

This reconciles eight already implemented scoped repairs, rather than inventing new fixes. After this reconciliation and separate launcher/wiki routing local verification, the [public register](PUBLIC_ISSUES.md) remains 228 findings: 48 verified published, 176 open/untriaged, 2 local-only pending hosted qualification, 1 partial and 1 disputed/historical. The aggregate GitHub #11 remains open; the register includes enhancements and qualification gaps, not 178 confirmed defects. No existing severity or issue ID is changed.
