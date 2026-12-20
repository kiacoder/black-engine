# From research to engine decisions

This guide connects the research archive to the decisions a Black Engine contributor has to make today. It describes the local review checkout, not a public release or a claim that the current state works on every platform. Keep dated findings unchanged; update the decision and link its evidence when a new run changes the answer.

| Problem | What we learned | What to do next |
|---|---|---|
| The same clouds need to work in a game and an engine demo | Share the authored data, not renderer assumptions. The v0.17 bake matches by decoded pixels; Stayborough and Project Horizon composite it differently. | Follow the [shared sky playbook](../wiki/Shared-Sky-Playbook.md). Preserve the accepted preset and compare from the same camera and time. |
| Clouds need variation without looking like two systems | Six formations from a single cumulus model gave distinct silhouettes. A separate wisp layer was tried and rejected. The enlarged visible sun is intentional and is independent of the lighting sun. | Use yaw, wind, contrast and shape motion for scene-level tuning. Rebake lobe/erosion data for truly different silhouettes. Do not solve an art request by changing scene lighting or the hotel. |
| A faster collision subroutine does not necessarily mean a faster tick | The sparse CCD index cut planner work and whole-tick time. In a sustained pile, it reduced checks but increased median time and did not finish more ticks. | Keep the opt-in default, test sparse and dense fixtures, and measure unfinished drift beside tail latency. See [physics field guide](../wiki/Physics-Experiments.md). |
| Pick a 3D solver for one next step, not for the entire engine | Jolt settled the tested pile earlier; Bullet had lower p99 tick time in that fixture. Neither result proves general superiority. | Keep Jolt for the walkable reference and Bullet as a cross-check. Do not promote the tiny CPU demo into a production 3D, GPU physics or lockstep claim. |
| The first game needs proof of a playable loop, not more renderer polish | A good preview validates movement, input, audio and atmosphere, not a hotel campaign. | Give the same room a stable identity in first-person and dollhouse views. Gate the next slice on interact, decorate, switch view, save, reopen and verify before adding more rooms. See [game integration](STAYBOROUGH_INTEGRATION.md). |
| An attractive screenshot can hide broken behavior | Scene captures, renderer timestamps, presented cadence and gameplay checks observe different things. | Follow the [validation ladder](../wiki/Validation-and-Benchmarks.md) and report exactly which layer ran. |

## Evidence from graphics research

- **Mesh and visibility:** Count unique source geometry, instance expansion and submitted triangles separately. A smaller visible set can still cost more if it breaks batches. Measure draw and command counts alongside timings; [Black-Mesh source trace](../wiki/Black-Mesh-Research-Trace.md).
- **Lighting:** Exact output and fewer candidate lights do not imply a frame-time win. The Station 04 tiled-lighting case kept the work reduction but did not show a robust timing gain; [engine case studies](../wiki/Black-Engine-Case-Studies.md). Keep direct lighting, indirect transport, and shadow-cache validity as separate questions.
- **Portability:** Record the actual adapter, selected backend, fallback state and presentation path. A shader build, CPU oracle or fallback cannot qualify a native renderer. A startup timeout is an unverified run, not a passed or failed comparison of pixels; [implementation evidence](../wiki/Implementation-Evidence-Guide.md).
- **Research candidates:** Sparse probes, radiance intervals and creative pipeline contracts belong in the [research atlas](../wiki/Repository-Research-Atlas.md) until they pass a relevant fixture. Do not use the project roadmap as a support table.

## Review checklist

1. Name one hypothesis, a fixed baseline, one change, and the observation that would disprove it.
2. Keep the fixture, camera or replay, inputs, defaults and qualification scope fixed. Where appropriate, include warm-up, sample count, p50, p99 and the exact boundary being timed.
3. Save both outputs and the invocation. For pixels, include a matched pair and classify any unexpected difference. For simulation, keep the first failing input and tick, and distinguish slow work from incorrect results.
4. State **verified**, **unverified**, or **proposal** for each path. Record negative results and why they constrain defaults.
5. Link the canonical guide from the wiki; keep detailed measurements in the original findings. Route remaining engineering work through [Next](NEXT.md), not a duplicate backlog here.
