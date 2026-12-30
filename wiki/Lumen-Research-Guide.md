# Lumen: hybrid tracing, caches and final gather

**Scope:** Daniel Wright, Krzysztof Narkowicz and Patrick Kelly, SIGGRAPH 2022. This is a dated architecture reading, not a feature matrix for later Unreal versions or a claim that Black Engine implements Lumen. [Course archive](https://advances.realtimerendering.com/s2022/) · [Reviewed PDF](../research/pdfs/lumen-siggraph2022-wright.pdf) · [Kiacoder's original reading](../research/14-lumen-deck-notes.md).

## Three jobs, three distinct sources of error

| Job | What the 2022 design shows | What can go wrong |
|---|---|---|
| Trace a ray | Try screen-space first, then hand off distance and hit state to a world-space method (p. 22). | Screen rays lose offscreen geometry; coarse proxies miss thin detail. |
| Evaluate a hit | The Surface Cache decouples lighting/material evaluation from each individual hit (pp. 56–66). | A ray can hit valid geometry yet sample a poorly covered or stale surface. |
| Gather into the image | Reuse nearby or prior radiance samples and reconstruct the result; the talk shows noisy raw traces and later reconstruction (p. 176 onward). | Disocclusion, missing contact information, history lag or a mismatched noise frequency. |

In the software path described in the deck, the global distance-field update composites static/dynamic bricks and uses a coarse volume for empty-space skipping (p. 42); short detailed mesh-distance traces can hand off to the global representation (p. 44). The talk’s optimization for nonuniformly scaled objects is a specific conservative approximation, not an instruction to treat a warped signed distance as a Euclidean distance.

## Why the cache is not just a texture

A surface can need different resolutions at different times. The deck describes reporting requested mips and recent uses from ray hits, compacting repeated feedback on the GPU, then transferring unique requests so the CPU can update page mappings (p. 66). This trades immediate allocation for amortized work. Residency, lighting refresh and cache sampling quality need separate counters. The feedback is about surface pages, not the same thing as where final-gather probes live.

## What the benchmark does and does not show

The PS5 run on *The Matrix Awakens* with hardware ray tracing and Far Field lists total Lumen pass costs of **6.38 ms at High** and **11.31 ms at Epic**, with different ray budgets and quality settings (p. 195). It is not end-to-end frame timing, an apples-to-apples backend comparison, or a target inherited by another engine.

**Suggested test:** Make a thin wall, an offscreen occluder and a lit surface with deliberately missing cache coverage. Toggle screen tracing, world-space fallback and cache lookup separately while the camera reveals the wall. Save hit distance, hit source and radiance. Do not adjust temporal blending until the inputs make sense.

Continue with [Global illumination](Global-Illumination.md), [Temporal debugging](Temporal-Debugging-Playbook.md) and [the Black-Horizon evidence trail](Black-Horizon-Research-Trace.md).

## Transfer to Black Engine

Compare the [SIGGRAPH 2022 course](https://advances.realtimerendering.com/s2022/) with the [CPU GI reference](../engine/black_horizon_gi_reference.h) and [probe tests](../tests/black_horizon_gi_probes_tests.cpp). Track the geometric intersection, source of surface radiance and reconstruction rule separately. A correct hit can return stale lighting, and a correct source value can still be smeared during reconstruction.
