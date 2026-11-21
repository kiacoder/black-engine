# Black Engine Research 09 — Shadows & Terrain

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

**Research date:** 2026-11-07 · **Researcher:** ZCode fleet (serpkite primary) · **Scope:** shadow representations (VSM/DFAO/contact), terrain representations (mesh terrain/voxel/world streaming). Reference tier GTX 1650-class. Evidence rules as briefs 01–08. Prior art banked: user's `ue5-8-mesh-terrain-masterclass.md` (2026-10-17), brief 05's Teardown findings.

---

## 1. SHADOWS

### 1.1 Virtual Shadow Maps (VSM) — the UE5 way

**Proven.**
- UE5 VSM = sparse 16k-page clipmaps per light, **page caching across frames is the key optimization** ([Epic VSM docs](https://dev.epicgames.com/documentation/unreal-engine/virtual-shadow-maps-in-unreal-engine), [seeles guide 2026](https://www.seeles.ai/resources/blogs/unreal-virtual-shadow-maps-guide)); SMRT (shadow ray truncation) gives soft area shadows from the page data.
- **The cost signature is invalidation:** a fully invalidated local VSM costs **~0.4–0.8ms per light per frame** ([strayspark open-world analysis, 2026](https://www.strayspark.studio/blog/virtual-shadow-map-optimization-open-worlds-ue5-7)); moving foliage tanks VSMs (Epic added dedicated foliage-distance mitigations; community cons-command lore confirms). VSM also wants Nanite (HW raster of pages at 16k is brutal without it).
- VSM is memory-hungry and complexity-hungry — it's a *many-lights, open-world* tool, not a potato tool.

### 1.2 Distance-field shadows / SDF shadows

**Proven.**
- UE computes per-mesh SDFs (generated offline at import, default ~4 texels/cm pipeline) for: DFAO, distance-field soft shadows, and Lumen's Global SDF. Quality limits documented: **~2m surface-transition band artifacts, poor thin geometry, SDF regeneration cost for deforming meshes** — which is why deforming characters don't get DF shadows in UE.
- RTSDF (brief 04) showed GPU SDF generation (voxelize + jump-flood) ≈ **3ms on 2080 Ti** for a scene — offline/import-time on our tier.

**Engineering read for BE:** BH needs the SDF anyway (G3, brief 02). **SDF soft shadows "free-ride" on BH's structure** — the same field that lights the scene shadows it. UE can't do this for characters (deforming SDFs too costly) — but Lightning IS a robot with rigid-armor parts: per-part analytic SDFs (quadrics! brief 04 §1.3 — spheres/cylinders have exact closed-form SDFs) + one blended field = character shadows without regeneration. **Analytic-quadric SDF for rigid robot parts is an unshipped trick, cheap and testable.**

### 1.3 Contact shadows & the small stuff

Screen-space contact/hard shadows (depth-buffer raymarch, ~few pixels) are commodity — every engine ships them, near-free. BE: ride the vis-buffer depth. No gap.

### 1.4 Shadow architecture verdict for BE

**Tiered, structure-sharing:** (1) potato tier: single cached directional CSM + screen contact + **SDF soft shadows where BH's field exists** (no VSM); (2) standard tier: sparse VSM-lite (page-cached, invalidate-on-move budgets enforced, G1's scheduler owns the pages); (3) the G-BH RIS tier (brief 08): shadow rays vs SDF, no shadow maps at all. **The one-shadow-structure question from the doctrine table resolves to: SDF is the shared structure; VSM-lite is the fallback, not the foundation.**

---

## 2. TERRAIN

### 2.1 UE 5.8 Mesh Terrain (banked + fresh)

**Proven (banked from user's masterclass doc + brief 01):** UE 5.8 replaces heightmaps with Nanite-sculpted 3D terrain — caves/overhangs via boolean layer system, texture-modifier sculpting. **Brand-new to Epic = no legacy, but also no ecosystem maturity** (community reports Mesh Terrain material issues, CPU-side Nanite-foliage pains persist on 5.8.x forums). Limitations not yet documented by Epic in a perf whitepaper — treat community reports as anecdotal, **unverified**.

### 2.2 The voxel lineage (Teardown et al.)

Banked (brief 05): Teardown = deterministic voxel edit commands, fixed-point, sparse occupancy, palette materials (spraycan blog), persistent destruction. Voxel-DAG compression story = brief 04 §1.2 (binary great, materials hard). Marching-cubes/transvoxel lineage = the mesh-ification route (generate triangles from fields); dual contouring = sharp-feature route. None shipped as AAA terrain *with* materials + streaming + physics together.

### 2.3 The BM-native terrain synthesis (our opening)

**Nobody ships terrain as "just more BM clusters":** UE keeps Landscape separate from Nanite (Mesh Terrain is a new parallel system); voxel engines keep terrain separate from their renderer. BE's doctrine (shared structures) says: terrain = BM clusters + BH SDF + G-BR-1 collision proxies, **one representation, three consumers** (render/light/collide). Destructible terrain = G-BR-4 edit-command log on the same cluster pages. This isn't a new algorithm — it's the *architecture claim* the constitution already mandates, now grounded: brief 01 (DAG), 02 (SDF), 04 (fields shipped as aux), 05 (Teardown edits), 08 (SDF shadows/lights). **Test:** dig-a-cave demo on reference tier — one edit updates mesh clusters, SDF, and collision; measure per-consumer update cost vs UE-style separate systems.

---

## RANKED OPENINGS

| Rank | Opening | Test | Stop |
|---|---|---|---|
| 1 | **Terrain-as-BM-clusters: one representation, three consumers** (render BM / light BH SDF / collide BR proxies; destruction via edit-command log) | Dig-cave demo; per-consumer update cost vs separate systems; p99 | If update cost exceeds 3× separate-system totals |
| 2 | **Analytic-quadric character SDF** (rigid robot parts get exact closed-form SDFs; blended into BH field; character shadows/AO with zero field regeneration) | Lightning silhouette: SDF shadow quality vs baked-DF; update cost on pose change | If blending artifacts visible or cost > 0.5ms |
| 3 | **VSM-lite page-cached tier with invalidation budgets** (0.4–0.8ms/light evidence = the budget to enforce; G1 scheduler owns pages) | Standard-tier many-light scene; enforce per-light invalidation budget | If cache misses dominate (moving-everything scenes) |

## DEAD ENDS TO AVOID
- ❌ VSM on potato tier as foundation — invalidation cost (0.4–0.8ms/light) + Nanite dependency; it's a fallback tier.
- ❌ DF shadows for deforming characters via regeneration — UE skips it for a reason; analytic quadrics instead.
- ❌ Assuming Mesh Terrain maturity — brand-new, thin documentation, community-reported pains.
- ❌ Voxel terrain with rich materials + streaming + physics as one system — nobody has shipped the combination; that's the opportunity AND the risk; scope via G-BR-4 commands.
- ❌ Heightmap legacy — we have none; never accept heightmap constraints "for compatibility."
