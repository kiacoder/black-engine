# Black Engine documentation map

**2026-11-23 authoritative checkpoint:** [REPOSITORY_CHECKPOINT_2026-11-23.md](REPOSITORY_CHECKPOINT_2026-11-23.md) is the current whole-engine resume point. Older milestone/checkpoint files remain historical evidence.

**2026-11-22 live checkpoint:** The current whole-engine checkpoint lineage begins at [REPOSITORY_CHECKPOINT_2026-11-21.md](REPOSITORY_CHECKPOINT_2026-11-21.md). Black-Mesh v1 static scope is accepted. Black-Horizon has reached **H3.4 / BH-040 sky-view + physical Sun background**: H1.0G/H2 supplies the Scene Sun, H3.1 supplies validated physical atmosphere inputs, H3.2 supplies a native **256x64 RGBA16F** transmittance LUT, and H3.3 supplies a dependent **32x32 RGBA16F** approximate multiple-scattering LUT. Native D3D12/Vulkan max CPU/GPU errors are **0.000477672** (transmittance) and **4.25056e-05** (`Psi_ms`). Fresh full Debug and Release acceptance is **67/67 enabled tests passed** (68 registered, Vulkan iGPU deliberately disabled). Next: Renderer/FrameGraph atmosphere integration, then direct-Sun atmospheric coupling and aerial perspective. See [H3](BLACK_HORIZON_H3.md). Historic archive docs stay dated.

**Last reconciled:** 2026-11-22
**Repository:** C:\Users\kiacoder\black-engine
**Documentation rule:** one current truth, one active task queue, one continuation handoff. Historical handoffs are archived, not treated as live status.

## Read in this order

0. [2026-11-23 repository checkpoint](REPOSITORY_CHECKPOINT_2026-11-23.md) — authoritative current cross-subsystem implementation, exact wrap verification and resume point.
0. [2026-11-21 private source and research checkpoint](REPOSITORY_CHECKPOINT_2026-11-21.md) — historical checkpoint retained for lineage.
0. [Horizon One scope charter](BLACK_HORIZON_V1_SCOPE_CHARTER.md) and [lighting research 21](../research/21-black-horizon-v1-lighting-foundations.md) — authoritative v1 lighting scope and research-to-implementation rationale.
1. [AI handoff](AI_HANDOFF.md) — self-contained instructions for the next AI continuing Black-Mesh.
2. [Current status](CURRENT_STATUS.md) — what is implemented, verified, measured, and still incomplete.
3. [Worktree checkpoint](WORKTREE_CHECKPOINT.md) — private snapshot scope, verification baseline and repository/publishing rules.
4. [Known gaps and risks](KNOWN_FAILURES.md) — unverified areas and open engineering risks.
5. [Backend open tasks](BACKEND_OPEN_TASKS.md) — the prioritized engineering queue; this is the only active backlog.
6. [Next checkpoint](NEXT.md) — the immediate resumable engineering task.
7. [Master plan](MASTER_PLAN.md) — product intent, non-negotiable engineering rules, and phase gates.
8. [RHI contract](RHI_CONTRACT.md) — normative backend-neutral device/API contract.
9. [Frame Graph contract](FRAME_GRAPH_CONTRACT.md) — normative graph/compiler/executor contract.
10. [RHI hosting record](RHI_HOSTING_CONTRACT.md) — historical platform bring-up evidence; consult current status for present support.
11. [Benchmark evidence](benchmarks/README.md) — provenance, methods, raw logs, and interpretation limits.
12. [Research index](../research/README.md) — research documents and Black-Mesh engineering findings.
13. [Publishing checklist](PUBLISHING.md) — future public-launch, SEO, licensing and Pages gates.
14. [Pages-ready landing page](index.md) — prepared content only; Pages remains disabled until explicit publication approval.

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
