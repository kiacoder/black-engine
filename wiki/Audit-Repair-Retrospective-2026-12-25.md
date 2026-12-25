# Black Engine audit repair retrospective: December 24–25, 2026

**Exact code checkpoint:** [f8fb86a](https://github.com/kiacoder/black-engine/commit/f8fb86afa3c197a488843c3e8e46faa9ade8b6d8), authored 25 December at 22:00:05 +03:30. This is a source-specific development-preview milestone, not an engine v1 certification.

Read the [full engineering record](../docs/BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md) for all 100 closure IDs, 58 first-parent integration/repair commits with exact dates, verification measurements, mistakes, corrections and the next-audit checklist.

| Area | Verified / originally tracked | Active carry-over |
| --- | ---: | ---: |
| Web | 15/15 | 0 |
| GPU | 22/57 | 35 |
| Application | 18/18 | 0 |
| Core | 5/49 | 44 |
| Tests | 11/11 | 0 |
| Docs | 14/14 | 0 |
| Repository | 15/15 | 0 |
| Total | 100/179 | 79 |

The maintainer removed solved records from the active dashboard before the next comprehensive audit. Of the 79 carry-over records, 77 are open/untriaged, one pending historical qualification, and one disputed/reference. Reports are not automatically confirmed independent bugs.

## Engineering takeaways

- One active main checkout; integrate histories and dependencies before retiring older worktrees. Preserve both CPU and GPU paths and distinct consuming games.
- Browser preview: build all three targets with both Emscripten 4.0.9 and 7.0.0; actual local exact-artifact WebGPU scenarios passed 8/8. Hosted WebGPU graphics steps without adapters are explicitly skipped, not passed.
- Native renderer: completion-protected staging/resize, encoder recovery, optional resources and retirement, bounded diagnostics, shader synchronization, shared ownership and independent transforms. Historical D3D12 teardown cause still unconfirmed; physical Linux native graphics not qualified.
- Test evidence: 18 supported native RHI phases, 2 CLI checks, bounded native recovery 2/2, queue hazards 4/4, seven-plane GPU lineage 37,265/37,265 pixels and 34,558 independent CPU checks. Controlled diagnostics are not arbitrary physical device-loss qualification.
- Repository: remove only redundant generated representations, retain exact source and historical objects, review binary identity by path. The current compact tree is not the Git history's pack size.
- Application: native Windows F2 visible editor edits the actual Scene transform/material/sky, with bounded validation, stale selection protection and in-memory undo/redo for baked sky. Actual Vulkan/D3D12 framebuffer changes 2/2. Cross-process Windows UI Automation and MSAA 26 controls; keyboard both directions 26/26, official NVDA 2026.3.3 announced 26/26; active system high contrast verified, 16.3:1 system text contrast. Original desktop settings restored. No general persistent authoring, nested scene hierarchy or formal whole-product accessibility claim.
- Publication: the sole current [Project Horizon release](https://github.com/kiacoder/black-engine/releases/tag/project-horizon-mountain-base-dev-20261225) predates the final editor source. Verified ZIP hash, executable attestation and extracted CPU asset preflight; its 12 gallery renders are prior native Vulkan captures and the montage is not gameplay video.
- Final native source hosted qualification: five applicable workflows, 10/10 jobs passed. The previous editor checkpoint's browser workflow passed 7/7. Read exact source-job links in the [retrospective](../docs/BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md); do not infer fresh hardware or SDK proof from a status badge.

## What went wrong and what changed

Initially the critical count was overstated; older Emscripten qualification and intermittent D3D12 attribution needed independent evidence. CI attempts exposed real host and SDK incompatibilities, and viewport-dependent pixel sampling produced misleading browser checks. The first accessibility implementation was only an in-process MSAA pass; external UI Automation initially saw generic panes. Explicit UIA metadata/patterns, correct Windows SDK include order and native status/focus events fixed this. The reader test stopped when the editor was not foreground to avoid observing unrelated windows. The reset dashboard had correct counts but vertically stacked towers; actual Chrome layout checks at 1226, 800 and 390 CSS pixels proved the corrected horizontal alignment. A test must establish the specific claim it is used to close, and every scope gap must remain explicit.

## Next review

Start with GPU and Core carry-over, pin the new report to a commit and compare historical IDs before declaring new findings. Record real reproducible evidence, not stale source assumptions. Follow [current status](../docs/CURRENT_STATUS.md), [NEXT](../docs/NEXT.md), [release gates](../docs/BLACK_ENGINE_V1_RELEASE_GATES.md), [known limitations](../docs/KNOWN_FAILURES.md), [rendering bug triage](Rendering-Bug-Triage.md) and [implementation evidence](Implementation-Evidence-Guide.md).
