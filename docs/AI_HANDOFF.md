# Black Engine — active engineering handoff

Source checkpoint [f8fb86a](https://github.com/kiacoder/black-engine/commit/f8fb86afa3c197a488843c3e8e46faa9ade8b6d8), 25 December 2026. Development preview. Read [current status](CURRENT_STATUS.md), [next checkpoint](NEXT.md), [version policy](VERSION_POLICY.md), and [master plan](MASTER_PLAN.md) first. [Complete prior working document (immutable e1d3afd snapshot)](https://github.com/kiacoder/black-engine/blob/e1d3afdffc1025fbf0e6158078aacc08f8670aaa/docs/AI_HANDOFF.md) contains the original extensive history, exact earlier test claims and dated handoffs.

## Working contract

- Inspect the existing main checkout, current Git status and actual code before changing a shared subsystem. Use the active repository, not a duplicate checkout.
- Preserve first-party engine logic and both CPU/GPU paths; do not silently substitute another backend or weaken the scoped feature. Existing approved import adapters are documented in [Article Zero](MASTER_PLAN.md).
- Verify on the smallest correct real fixture and report the exact backend/adapter, revision and results. Distinguish static/unit policy tests, real native graphics, browser rendering, compiler checks, and skipped capability gates.
- Final code checkpoint f8fb86a passed 10/10 jobs across five applicable workflows; 73c9780 browser 7/7. Earlier code checkpoint e1d3afd passed all 13 jobs across four workflows. The exact CI-built WebGPU artifacts 17853381274 (4.0.9) and 17853226533 (7.0.0) passed all eight strict actual local Chrome smoke scenarios. No unsafe flags, external renderer or substitute API. Preview only; hosted WebGPU lacks an adapter and its graphics steps are explicit skips.
- The historical BE-001 intermittent Intel D3D12 crash remains unconfirmed. Recent complete teardown/pixel/HDR and focused ordered-lifetime tests are useful evidence but not a proof of the historical cause. Keep failure evidence, symbols and exact scope.
- Do not claim Nanite parity, photogrammetry unique-data scale, end-to-end FPS or full native production browser parity from controlled fixtures. See [known limitations](KNOWN_FAILURES.md).

## Continuation and history

The owner's active bug register has 79 remaining records; 100 verified closures are retired from active rows and kept as historical deduplication evidence. Read the [detailed 24–25 December audit retrospective](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md) for timeline, repair IDs, evidence and lessons. The application lane is 18/18 for the supported Windows scope, not full production conformance. The [current engineering backlog](BACKEND_OPEN_TASKS.md) and [v1 gates](BLACK_ENGINE_V1_RELEASE_GATES.md) define broader work; [NEXT](NEXT.md) contains the immediate continuation. All dated source-specific evidence remains in the tracked reports or prior immutable Git snapshots. Do not append the same milestone paragraphs to CURRENT_STATUS, NEXT and AI_HANDOFF.

Historical local-only Project Horizon cinematics (v55–v61) and BVG raw captures were recorded as artifacts on the development machine, not public repo files. Refer to [Project Horizon findings](PROJECT_HORIZON_FINDINGS.md), [BVG evidence](BVG_CURRENT_EVIDENCE.md) and their tracked summaries. Public clones are not guaranteed to contain raw screenshots/logs.

For dated plans, rejected experiments and older claims consult the prior handoff snapshot, [archive navigator](archive/INDEX.md), [project history](BLACK_ENGINE_HISTORY.md), and [research index](../research/README.md).
