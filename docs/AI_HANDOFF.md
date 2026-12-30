# Black Engine — active engineering handoff

## GPU handoff - 30 December 2026

Start with [final GPU qualification](GPU_SHADOW_QUALIFICATION_2026-12-30.md). Published [02bc48e](https://github.com/kiacoder/black-engine/commit/02bc48ed8bfcc0b99e207e1935d7f744e74ee4cf) passed 43/43 native CTests, the shadow-enabled five-camera terrain replay, and [10/10 hosted push workflows plus the dynamic main check](https://github.com/kiacoder/black-engine/actions?query=sha%3A02bc48ed8bfcc0b99e207e1935d7f744e74ee4cf). The earlier 29/31 candidate and rejected fine-derivative experiment remain in the [historical handoff](GPU_QUALIFICATION_HANDOFF_2026-12-30.md). #7 is a scoped verified repair; #8 is an investigation with bounded parity evidence, not a second confirmed bug fix. Retain broader shadow quality and streamed/alpha-clustered qualification gaps.

Engineering checkpoint: 30 December 2026. Development preview. Read [current status](CURRENT_STATUS.md), [next checkpoint](NEXT.md), [version policy](VERSION_POLICY.md), and [master plan](MASTER_PLAN.md) first. [Complete prior working document (immutable e1d3afd snapshot)](https://github.com/kiacoder/black-engine/blob/e1d3afdffc1025fbf0e6158078aacc08f8670aaa/docs/AI_HANDOFF.md) contains the original extensive history, exact earlier test claims and dated handoffs.

## Check a claim before editing

1. Identify the revision. Use `git status --short` and `git rev-parse HEAD` to distinguish local experiments from committed code. For a release, use its own source revision.
2. Follow the [build targets](../CMakeLists.txt) to the implementation and the relevant test. Use `ctest --test-dir build -C Release -N` to see which tests this configuration registered. A listing is not a test result.
3. Record the platform, backend, fixture and remaining limits in the subsystem report. Link it from the [documentation map](README.md) or [wiki](../wiki/README.md). Keep roadmap goals, measured results and public availability separate.

## Working contract

- Inspect the existing main checkout, current Git status and actual code before changing a shared subsystem. Use the active repository, not a duplicate checkout.
- Preserve first-party engine logic and both CPU/GPU paths; do not silently substitute another backend or weaken the scoped feature. Existing approved import adapters are documented in [Article Zero](MASTER_PLAN.md).
- Verify on the smallest correct real fixture and report the exact backend/adapter, revision and results. Distinguish static/unit policy tests, real native graphics, browser rendering, compiler checks, and skipped capability gates.
- Final code checkpoint f8fb86a passed 10/10 jobs across five applicable workflows; 73c9780 browser 7/7. Earlier code checkpoint e1d3afd passed all 13 jobs across four workflows. The exact CI-built WebGPU artifacts 17853381274 (4.0.9) and 17853226533 (7.0.0) passed all eight strict actual local Chrome smoke scenarios. No unsafe flags, external renderer or substitute API. Preview only; hosted WebGPU lacks an adapter and its graphics steps are explicit skips.
- The historical BE-001 intermittent Intel D3D12 crash remains unconfirmed. Recent complete teardown/pixel/HDR and focused ordered-lifetime tests are useful evidence but not a proof of the historical cause. Keep failure evidence, symbols and exact scope.
- Do not claim Nanite parity, photogrammetry unique-data scale, end-to-end FPS or full native production browser parity from controlled fixtures. See [known limitations](KNOWN_FAILURES.md).

## Editor handoff

Read [native level editor and project formats](BLACK_ENGINE_EDITOR.md) before touching editor code. Keep one authoritative Scene and immutable mesh/material owners; worker jobs capture immutable data, never access live UI or renderer, and publish only through exact UI-thread revision checks. Do not mark post-capture edits clean, overwrite conflicting disk bytes, or mutate the original source assets. Keep V5 standalone, V7 default managed, and explicit opt-in V8 formats compatible with existing readers. Separate local WARP correctness, hosted CI and physical native graphics. [Benchmark measurements](PUBLIC_BENCHMARKS.md) explain what has and has not been timed.

## Audio handoff

Read [Black Echo roadmap](BLACK_ECHO_AUDIO_ROADMAP.md). Keep PCM ownership immutable, queue admission separate from execution and sample-rate mixing allocation-free. Playback-rate and Doppler tests are reference CPU checks, not a physical acoustic qualification. CPU direct-path material-box occlusion and two-band filtering are verified; first-reflection geometry and a standalone wet-only delay reference are verified. Live voice reflection history/tails and smooth tap updates are verified. Late-room reverb, Scene entity acoustic binding and authored room-zone selection are now qualified in bounded CPU/Windows fixtures. Next: checked WAV/streaming asset ownership, anti-aliased conversion, persistent editor audio components, optional GPU acoustic queries, HRTF/license review and Linux/browser output. Do not claim production sound quality or physical acoustics from endpoint completion.

## Continuation and history

Use the [public issue register](PUBLIC_ISSUES.md) for active reported findings and status, and the [dated audit retrospective](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md) for historical repair IDs, evidence and lessons. The earlier 24–25 December scoped counts are historical, not the current backlog. Preserve failures and pending qualifications; the [next checkpoint](NEXT.md) contains the immediate continuation. Detailed evidence belongs in one canonical report.

Historical local-only Project Horizon cinematics (v55–v61) and BVG raw captures were recorded as artifacts on the development machine, not public repo files. Refer to [Project Horizon findings](PROJECT_HORIZON_FINDINGS.md), [BVG evidence](BVG_CURRENT_EVIDENCE.md) and their tracked summaries. Public clones are not guaranteed to contain raw screenshots/logs.

For dated plans, rejected experiments and older claims consult the prior handoff snapshot, [archive navigator](archive/INDEX.md), [project history](BLACK_ENGINE_HISTORY.md), and [research index](../research/README.md).
