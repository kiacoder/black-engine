# Black Engine Research 11 — Nanite Deep Dive (2024–2026 developments)

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

**Research date:** 2026-11-07 · **Researcher:** ZCode fleet (serpkite + web_reader) · **Extends brief 01** with: Karis's 2026 Tessellation blog series, Bevy's open virtual-geometry implementation lessons (0.14–0.16), UE 5.4–5.6 Nanite feature evolution, Blackwell Mega-Geometry APIs. Reference tier GTX 1650-class. Evidence rules as briefs 01–10.

---

## 1. NANITE TESSELLATION — KARIS'S OWN 2026 WRITE-UP SERIES

Karis is publishing the internal design of Nanite Tessellation (shipped UE 5.4) as a blog series (Feb–Mar 2026, [graphicrants.blogspot.com](http://graphicrants.blogspot.com/2026/02/nanite-tessellation.html) — intro, possible approaches, how-to-tessellate, Nanite+REYES, variable-sized work; vertex dedup/vis-buffer/wrap-up marked "coming soon"). Direct quotes and details from the fetched posts:

**Why amplification at all (his framing):** "My argument was that amplification approaches are not a general purpose solution… They can't change the genus of a surface. A simplification approach would always be needed." Nanite = the general solution; tessellation = the *compression* solution — "1 [displacement] value compared to 5+" per-point values, "nothing beats not having that data at all." Procedural texturing/detail can beat any explicit storage.

**The Fortnite scalability insight:** when a huge scalability range is needed, "art teams have been more comfortable **authoring for low or mid and amplifying up** rather than authoring for high and simplifying down" — artists control low-poly abstraction manually; automatic simplification can't move detail between domains.

**Architecture (Nanite+REYES post):**
- Nothing in Nanite's data structure changes; clusters' triangles become **patches with a displacement function**; `ClusterRasterize` computes TessFactors per triangle — ≤1: displace+rasterize; ≤MaxDiceFactor: dice queue; else: split queue
- **PatchSplit:** recursive implicit-tree splitting via barycentric subpatches (3×16:16 fixed-point barycentrics, 25-bit cluster + 7-bit tri index = tight struct); displacement bounds come from **user-specified max range** (flagged by Karis as the top artist-error source — bloated bounds destroy culling)
- **Persistent threads DEPRECATED on PC:** the recursive splitter shipped as persistent-threads + global MPMC queue, but "not D3D spec compliant… not guaranteed forward progress on all GPU architectures. On PC… the support burden wasn't worth it for the perf improvement" — now multipass everywhere except consoles. **Directly validates our brief-01 note; persistent threads are a console-only tool.**
- **PatchRasterize scalar-load problem:** per-patch scalar float work lands on vector units on RDNA3 (no scalar float ops); Rune Stubbe's fix: one wave processes *multiple patches simultaneously* (3 corner threads each, then loop with `WaveReadLaneAt`) to vectorize per-patch work
- **"Don't normalize":** dropping vertex-normal normalization after interpolation makes all transform math linear → base positions/normals transform once per patch and are shared — "moving work from DS to VS"; the normalize convention is "arbitrary"
- **SW-raster-only patches:** REYES micropoly never reaches HW-raster size thresholds → no HW path, no extra permutations; costs: near-plane triangles **culled not clipped** (small enough to look identical), stretched triangles clamped to 64px screen rect (worst case shows surface tearing), **no automatic DS derivatives** — UV mip derivatives reconstructed via chain rule with per-mesh averaged UV density (per-vertex tangent-style storage rejected for memory)
- Their pipeline now has **two programmable blocks** (`ClusterRasterize`, `PatchRasterize`), each a DispatchIndirect *per material using programmable features* — artist-programmable stages deliberately minimized (permutation + scheduling reasons)

**BM implications:** (1) displacement-as-compression is Epic's own roadmap — our G5 foliage/implicit clusters compete in the same space; (2) multipass > persistent threads on PC is now *Epic's own shipping conclusion*; (3) the 64px stretch clamp shows SW-raster robustness limits we must design for; (4) material-programmable-dispatch minimization = our few-permutations pillar validated in production.

---

## 2. BEVY VIRTUAL GEOMETRY — THE OPEN-SOURCE REIMPLEMENTATION LEDGER

JMS55's Bevy 0.14→0.16 series ([0.15](https://jms55.github.io/posts/2024-11-14-virtual-geometry-bevy-0-15/), [0.16](https://jms55.github.io/posts/2025-03-27-virtual-geometry-bevy-0-16/)) is the most detailed public Nanite-reimplementation journal. Key lessons, quotes:

**DAG quality is everything:** "I've said it before, and I'll say it again — **DAG quality is the most important part of virtual geometry (and the hardest to get right)**." meshoptimizer's `buildMeshlets` optimizes for culling/vertex-reuse, *not* virtual geometry — we want minimal shared vertices between clusters. His METIS recipe: nodes=triangles, edges weighted by shared-vertex count, **UFactor=1**, **undershoot partition count** (`partitions = tris.div_ceil(126)` for 128-tri clusters) — "the secret ingredients." Result: no more tiny <10-tri clusters getting "stuck" in the DAG.

**Cluster sizing:** moved 64v:64t → **255v:128t** ("2v:t ratio fills meshlets better"; note meshoptimizer caps at 255 vertices — Nanite's real limit unknown publicly).

**Software raster — his hard-won advice:** "My advice to others working on virtual geometry is to **skip software raster until close to the end**… software raster is only a 10–20% performance improvement over mesh shaders in most scenes." Don't get clever with visible-triangle buffers for HW raster — "stick to writing out visible cluster IDs and have the vertex shader ignore extra triangles."
His SW raster: 1 workgroup per cluster (≤128 threads), vertices→groupshared→barrier→1 thread/triangle→bbox iteration (pixel or scanline variant chosen by bbox aspect) → `atomicMax` on packed `u64(depth<<32|cluster|tri)` vis buffer. **Missed pixel-center-in-triangle checks in the scanline variant = visible artifacts** (slides omit it).

**Practical wins he found:**
- **Texture atomics > buffer atomics** for the vis buffer (cache behavior) — +0.42ms in his demo; and `discard` on background pixels in the depth/material resolve **doubled resolve-pass performance**
- Clearing an R64 storage texture via `clear_texture` cost **0.68ms** (vkCmdCopyBufferToImage of zeros!) — custom compute clear much faster. (wgpu limitation; D3D12 has proper fast clears — but the lesson: profile your clears)
- **Per-meshlet vertex copies + compression:** to unblock streaming (meshlets must be independently loadable), vertex data duplicated per meshlet then crushed: fixed-point quantization (shared `p` per mesh — per-meshlet p causes cracks!), per-channel min/max remap, **packed bitstream with ceil(log2(range)) bits per channel**
- **Screen-space-derived tangents** (Mikkelsen Surface Gradient framework): −16 bytes/vertex, replaces stored tangents; slight curved-surface inaccuracy; mikktspace handedness sign quirk unresolved
- **Culling is the biggest bottleneck** (BVH-based culling on his roadmap; work-in-progress burnout documented)
- **Asset loading:** bincode/serde → bytemuck POD casts = **102ms→12ms** for a 5MB mesh (8.5×)
- 1D indirect dispatch hits AMD's 65535-workgroup-per-dimension limit → GPU-side 1D→2D remap pass

**Blackwell/Mega Geometry (from his 0.16 notes):** NVIDIA's RTX 50 adds **CLAS** (cluster-level acceleration structures — cheaper RT BVH building for meshlets, compressed opaque format on Blackwell) + demos for animated geometry, dynamic tessellation, full virtual geometry via RT; meshoptimizer 0.23 added `meshopt_partitionClusters`/`buildMeshletsFlex`/`computeSphereBundle`-class APIs for DAG building. **RT × virtual geometry integration is being solved by vendors via CLAS — matters for our BH RT tier and G7.**

---

## 3. UE 5.4–5.6 NANITE EVOLUTION (verified features)

- **5.4:** Nanite Tessellation/displacement ships (above); artist-facing guides stress displacement-range discipline
- **5.5:** **experimental skinned meshes** (community summaries; brief 01's "animated virtual geometry unshipped" stands — experimental ≠ shipped-quality; **re-verify scope in UE 5.8 docs before relying**)
- **5.6:** Nanite foliage improvements + tessellation terrain fixes (community-forum verified); **5.8 docs** confirm tessellation = "dynamic programmable displacement… modified at runtime using a displacement map or procedural material" ([Epic Nanite docs](https://dev.epicgames.com/documentation/unreal-engine/nanite-virtualized-geometry-in-unreal-engine))

---

## RANKED IMPLICATIONS FOR BM (updates to Gap Map)

1. **G2 (animated virtual geometry) has an experimental precedent** — Epic crossed the line in 5.5; the gap is now "production-quality," not "unshipped." Skinning-at-cluster-level remains the open design space.
2. **Displacement-as-compression (Karis) should merge with G5** — implicit/field detail and displaced base cages are the same idea; our BM spikes should treat displacement fields as a first-class BM citizen from day one (author low, amplify up — artists prefer it).
3. **METIS recipe banked** (UFactor=1, undershoot partitions, shared-vertex-weighted edges) — Spike A's cluster builder starts here, not from scratch.
4. **SW raster later, DAG first** — Bevy's burnout-informed sequencing matches our spike order (Spike A/B before D).
5. **Texture atomics + background-discard + fast clears** — free implementation lessons for Spike D.
6. **Persistent threads: console-only** — Epic removed them from PC paths; our PC-first pipeline designs multipass from the start.
7. **CLAS/Mega Geometry** — new input for G7 (one pipeline spanning triangles+RT) and the BH HWRT tier.

## DEAD ENDS / CAUTIONS ADDED
- ❌ Persistent threads on PC — Epic's own removal decision.
- ❌ Storing per-meshlet quantization factors independently — cracks between clusters.
- ❌ Skipping pixel-center checks in scanline SW raster — artifacts (slide-deck omission).
- ❌ Assuming 64v:64t; 255v:128t tested better in the open implementation.
- ❌ Treating 5.5 "skinned Nanite" as solved — experimental; verify scope on 5.8.


## Consolidated follow-up (2026-12-27)

This dated Nanite deep-dive remains preserved as its original research snapshot. Its findings are now integrated with research 01 and the Black-Mesh engineering record in [Research 31 — Nanite and virtualized geometry](31-nanite-deep-research-2026-12-27.md). See also the [wiki guide](../wiki/Nanite-and-Virtualized-Geometry.md).
