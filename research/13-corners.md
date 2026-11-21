# Black Engine Research 13 — The Corners: Lumen Graveyard (full read) + Simplification + Honest Gap Ledger

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

**Research date:** 2026-11-07 · **Researcher:** ZCode fleet · **Trigger:** Director challenge: "are you sure you searched the corners of the internet?" Answer: no — this brief fixes the highest-value gaps and records what STILL isn't researched. Evidence rules as briefs 01–12.

---

## 1. "JOURNEY TO LUMEN" — FULLY READ (was indexed before; now complete)

Narkowicz, The Coalition, 2022 ([post](https://knarkowicz.wordpress.com/2022/08/18/journey-to-lumen/)). The graveyard, in order:

1. **Triangles as software trace structure: discarded immediately** — "we won't be able to beat a hardware solution at its own game."
2. **Surfels as primary trace structure: discarded** — need high density; updating/tracing millions of surfels too expensive. (BUT surfels returned later — as the *card clustering* primitive.)
3. **Heightfield "cards"** (the origin of Lumen's card concept!): min-max quadtree raymarching, full mip chain with height+albedo+lighting, opacity holes (chain-link fences), **depth dilation at capture** (so HW bilinear never interpolates invalid depth), 4-node BVH **rebuilt every frame on CPU** and uploaded. This WAS the Lumen v0 tracer.
4. **Card placement saga:** GDF-based runtime placement (camera-dependent = finicky, discarded) → BVH-node-per-card (BVH nodes bad proxies, discarded) → surfel clustering with freely-oriented cards (worked on simple shapes, failed to converge on complex) → **final: axis-aligned cards from surfel clusters, per mesh, at import.**
5. **Cone tracing** (heightfields' unique power): pre-filtered single cone = thousands of rays → no denoiser, no ghosting. The killer problem: **partial cone occlusion across unsortable, intersecting heightfields = unordered transparency again.** Their fix: assume no card overlap (over-occlude, never leak) + **Weighted Blended OIT for radiance accumulation — which "worked pretty well for short GI rays"** despite leaking on primary rays. *(Directly relevant to our G-MAT-2: WBOIT-class accumulation inside a GI ray loop is production-proven.)*
6. **Voxel cone tracing as the merged far-field** (Craygin's 2011 lineage): trace continuation was born here (heightfields short distance → voxel cones far). Leaking from aggressive merging; fixes tried: sample voxels only near GDF surface, **voxelize mesh interiors** (fixes thick walls, over-occludes), force-terminate on GDF hit, voxel bit bricks (8³ one-bit, 2-level DDA) and per-face-transparency voxels — **both less effective than distance fields and slow (no empty-space skipping).**
7. **The irony:** tracing a Global Distance Field + shading hits from a merged card volume was DISCARDED mid-journey as a "replacement" — then became the shipped architecture 2 years later when re-framed as far-field-only.
8. **The numbers:** prototype on RX Vega 64 @1080p = **25.56ms total** (3.86 radiosity / 2.26 direct / 8.48 prefilter+voxel injection / 5.50 card diffuse GI / 5.46 card reflections). "Lumen in the Land of Nanite" as forcing function: full rewrite, heightfields→distance fields (missing coverage = lost energy instead of leaking), **<8ms on PS5 shipped, ~4ms today.**

**BH lessons (hard, specific):**
- The winning architecture emerged from *discard*, not design. Our BH spikes must be cheap enough to discard.
- **"Missing coverage = lost energy; leaking = unacceptable"** — the asymmetry principle that drove every Lumen decision. BH's fallback tiers should adopt it verbatim (dark > glowing walls).
- Cone tracing died from transparency-accumulation complexity; SDF tracing has the same family of problems (thin walls) but better empty-space skipping — the brief-02/04 analysis holds, now with the graveyard as proof of what fails.
- WBOIT for short-GI-ray radiance accumulation: banked for G-MAT-2/G-LIGHT design.
- Prefiltering (mip cone tracing) **increased leaking** once mixed with unfiltered screen traces — consistency of filtering across trace types matters more than per-type optimality.

## 2. SIMPLIFICATION CORNER (the "hardest part" per Bevy)

- Canonical: **Garland & Heckbert QEM** ([CMU page](https://publications.ri.cmu.edu/surface-simplification-using-quadric-error-metrics/)) — iterative edge collapse minimizing quadric error; the base every virtual-geometry system builds on.
- Variants banked from search: Willmore-energy-weighted QEM (surface-feature-aware collapse costs), curvature error metrics via algebraic spheres, textured-mesh QEM (Hoppe's modified quadric), proximity-aware multi-mesh joint decimation (relevant to DAG merge across cluster boundaries).
- **What's still NOT publicly solved and matters for BM:** Nanite's specific choices — per-group boundary vertex locking policy, error metric combining positional+normal+attribute error with monotonic screen-space bounds, and how group boundaries stay watertight across LOD levels. Bevy confirmed the difficulty ("DAG quality… hardest to get right") but the full recipe is Epic-private. **This is Spike A/B's actual research content — the literature gives QEM; the boundary policy is where BM's invention lives.**

## 3. HONEST GAP LEDGER — what remains unresearched (the commitment list)

| # | Corner | Why it matters | When |
|---|---|---|---|
| 1 | Full fetch: Lumen SIGGRAPH 2022 PDF + Richermoz hardware-VT PDF + Karis remaining tessellation posts (variable-sized work, vertex dedup, vis-buffer) | Currently indexed/partial | Before BM Spike B/D, BH Spike A |
| 2 | DDGI paper math (octahedral maps, depth moments, relocation) | G3's core algorithm | Before BH Spike A |
| 3 | Occlusion culling beyond Nanite: research lineage (two-pass HZB variants, GPU BVH culling, Hi-Z streaming — Karis's "streaming HiZ" unsolved item) | G8 | Before BM Spike C |
| 4 | Virtual memory page tables / GPU address space design (how Nanite maps pages; DX12 reserved resource internals) | BM Spike E | Before Spike E |
| 5 | Light grids / probe occlusion details beyond briefs 02/12 | G3, G-LIGHT-2 | Before BH Spike A |
| 6 | Shader permutation management & PSO precaching internals (FastGeo study banked; full design space not) | Few-permutations pillar | Phase 1.0 |
| 7 | Editor/tooling UX research (the "afternoon pillar" has ZERO research: Godot's UX wins, Blender's learnability studies, onboarding funnels) | Pillar 4 | Before Year 3 tooling |
| 8 | Animation runtime internals beyond brief 06 (pose search data structures, GPU skinning pipelines) | G2/CHAR | Before character spikes |
| 9 | DirectStorage deep internals + .bsx format design space | G1 | Before Phase 1.0 asset contract |
| 10 | Armilary-invention feasibility pre-checks (each spec'd idea vs this research corpus) | constitution | Ongoing |

**Rule adopted:** every spike that touches a numbered corner updates this ledger; no spike starts on a corner marked "before X" until its research exists. **The research phase is never "done" — it's paced ahead of the build.**
