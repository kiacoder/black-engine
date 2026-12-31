# Documentation archive index

**History navigator:** [Development history](../BLACK_ENGINE_HISTORY.md) · [Complete commit ledger](../BLACK_ENGINE_COMMIT_LEDGER_2026-12-22.md).

**Archived:** 2026-11-16
**Purpose:** preserve all historical handoffs and snapshots while removing them from the active project-navigation path. Nothing in this archive is deleted or silently rewritten.

## Current documents to read instead

- ../README.md — documentation map and source-of-truth policy.
- ../CURRENT_STATUS.md — one current implementation and verification snapshot.
- ../MASTER_PLAN.md — current product constitution and strategic gates.
- [Black Forge](../BLACK_FORGE_TASK_ROADMAP.md) — unified development task roadmap.
- [Bug Towers](../PUBLIC_ISSUES.md) — separate audit finding register.
- [BACKEND_OPEN_TASKS](../BACKEND_OPEN_TASKS.md) — retained Black-Mesh detail and dated evidence.
- ../NEXT.md — one continuation checkpoint.
- ../../research/README.md — curated research index.
- ../../research/BLACK_MESH_FINDINGS.md — consolidated Black-Mesh findings.

## What is archived

### 27 dated session handoffs

All 27 files matching HANDOFF*.md that previously lived directly in docs/ were preserved under handoffs/. Their substantive historical text is retained; relative links were adjusted where necessary so references still resolve after relocation.

They include:
- 2026-11-10 and 2026-11-13 project state and early backend bring-up.
- 2026-11-14 frame/RHI implementation and early measured optimization work.
- 2026-11-15 wave reports 3–10, closeout, RHI multi-dispatch hardening, and the first CPU LOD prototype.
- 2026-11-16 Spike B audit, formal Spike C GPU-culling report, CPU geometric-error/parent representation/recursive LOD/neighbor graph/connected clusters/frontier milestones, and a Gemini continuation handoff.

These are chronological records of what a session reported at that time. Later source/tests may supersede them. A handoff is not a specification and must not override current code or a current contract.

### Historical snapshots

The following docs snapshots were moved to snapshots/:
- FOUNDATION.md — early engine/foundation contract snapshot.
- GAP_MAP.md — earlier research opportunity ranking, not the active backlog.
- PROJECT_BRIEFING-2026-11-13.md — dated briefing snapshot, not current project truth.

### Superseded task ledger

The previous long, append-heavy BACKEND_OPEN_TASKS.md was preserved byte-for-byte as:

ledgers/BACKEND_OPEN_TASKS-legacy-through-2026-11-16.md

It contains useful historical measurements and task history. Its duplicate headings, appended milestone records, and mixed status/roadmap material are why a clean active ledger was created at docs/BACKEND_OPEN_TASKS.md. Do not continue editing the archived copy.

## Archive rules

1. Preserve original files for provenance; do not delete them because a newer status exists.
2. Do not add new handoffs here during normal work. Replace docs/NEXT.md instead.
3. Do not treat old checkboxes or benchmark snapshots as current. Reconcile them against current source, tests and raw logs.
4. If a historical claim is still useful, carry it into a current document only after checking the evidence and its scope.
5. Raw benchmark captures remain in docs/benchmarks and are not part of this archival move.

## 25 December 2026: active-doc consolidation

The active status, next, handoff and documentation-map pages are now maintained as concise checkpoints. Their full former text remains available at immutable [CURRENT_STATUS](https://github.com/kiacoder/black-engine/blob/e1d3afdffc1025fbf0e6158078aacc08f8670aaa/docs/CURRENT_STATUS.md), [NEXT](https://github.com/kiacoder/black-engine/blob/e1d3afdffc1025fbf0e6158078aacc08f8670aaa/docs/NEXT.md), [AI_HANDOFF](https://github.com/kiacoder/black-engine/blob/e1d3afdffc1025fbf0e6158078aacc08f8670aaa/docs/AI_HANDOFF.md) and [documentation map](https://github.com/kiacoder/black-engine/blob/e1d3afdffc1025fbf0e6158078aacc08f8670aaa/docs/README.md) snapshots. Existing report files remain in place; no duplicate repository or historical document copies are needed. Editorial repairs to archived links, corrupted punctuation and unsupported capability wording retain the original commit history and clearly mark historical scope. Do not repeat dated milestone prose in the live pages; link the canonical report. Target fewer than 200 lines in each active checkpoint.
