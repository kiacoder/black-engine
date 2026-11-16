# Black Engine documentation map

**Last reconciled:** 2026-11-16
**Repository:** C:\Users\kiacoder\black-engine
**Documentation rule:** one current truth, one active task queue, one continuation handoff. Historical handoffs are archived, not treated as live status.

## Read in this order

1. [Current status](CURRENT_STATUS.md) — what is implemented, verified, measured, and still incomplete.
2. [Master plan](MASTER_PLAN.md) — product intent, non-negotiable engineering rules, and phase gates.
3. [Backend open tasks](BACKEND_OPEN_TASKS.md) — the prioritized engineering queue; this is the only active backlog.
4. [Next handoff](NEXT.md) — the single resumable checkpoint for the next development session.
5. [RHI contract](RHI_CONTRACT.md) — normative backend-neutral device/API contract.
6. [Frame Graph contract](FRAME_GRAPH_CONTRACT.md) — normative graph/compiler/executor contract.
7. [RHI hosting record](RHI_HOSTING_CONTRACT.md) — historical platform bring-up evidence; consult current status for present support.
8. [Benchmark evidence](benchmarks/README.md) — provenance, methods, raw logs, and interpretation limits.
9. [Research index](../research/README.md) — research documents and Black-Mesh engineering findings.

## Source-of-truth rules

When two documents disagree, use this precedence:

1. **Source code and tests** define actual behavior.
2. **RHI and Frame Graph contracts** define intended public semantics and explicit limitations.
3. **CURRENT_STATUS.md** records the latest verified implementation state. It must never promote an untested claim.
4. **BACKEND_OPEN_TASKS.md** records future work; it does not redefine what is already implemented.
5. **Research reports** explain evidence, experiments, and engineering rationale. Their conclusions must be dated and scoped.
6. **NEXT.md** is a navigation/handoff note, not a second status ledger.
7. **docs/archive/** contains historical snapshots. It is provenance, not active guidance.

A capability has three distinct states: **implemented** (source exists), **tested** (automated test passes), and **hardware-verified** (the full path has executed on identified hardware). Never conflate them.

## Directory map

| Path | Purpose | Editing rule |
|---|---|---|
| CURRENT_STATUS.md | Current implementation and verification snapshot | Update after meaningful implementation/test changes |
| MASTER_PLAN.md | Long-term project direction and acceptance gates | Change only when product direction or phase gates change |
| BACKEND_OPEN_TASKS.md | Single active prioritized backlog | Close/reprioritize tasks here; do not create another live backlog |
| NEXT.md | One resumable session checkpoint | Replace it at each handoff; do not create numbered waves |
| RHI_CONTRACT.md | Public RHI contract and changelog | Amend with implementation and contract tests together |
| FRAME_GRAPH_CONTRACT.md | Frame Graph semantics and current scope | Keep graph capabilities separate from raw RHI capabilities |
| benchmarks/ | Raw JSONL/TXT captures and methodology | Preserve raw records; never hand-edit measured rows |
| archive/handoffs/ | All prior dated session handoffs | Retain as historical evidence; do not append current status |
| archive/snapshots/ | Superseded foundation/gap/briefing snapshots | Retain provenance; consult current docs instead |
| archive/ledgers/ | Prior monolithic active ledger | Historical measurements and decision trail |
| ../research/ | Technical research, spike reports, source catalogues | Keep conclusions tied to reproducible evidence |

## Rules that prevent documentation drift

- Do not create another HANDOFF-YYYY-MM-DD-waveN.md. Replace NEXT.md.
- Do not duplicate current status in research or handoffs. Link to CURRENT_STATUS.md.
- Every benchmark claim must link to raw evidence and state the workload, build, hardware, units, and limits.
- Label historical snapshots with their date. A later file does not automatically supersede every result in an earlier file; explain the scope.
- A test count is incomplete without registered, enabled, passed, failed, and disabled counts.
- A speedup claim requires a comparable baseline. Absolute timings and fanout sensitivity are not speedups.
- A subsystem milestone is not product completion. Black-Mesh remains open until the full vision gates are met.

## Historical archive

[Archive index](archive/INDEX.md) explains how the previous 27 handoffs and superseded snapshots were retained. The archive is deliberately excluded from the current navigation path so a new session cannot mistake a dated handoff for current truth.
