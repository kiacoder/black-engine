# Black Engine Research 14 — Lumen SIGGRAPH 2022 Deck: Full Read Notes

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

**Source:** `research/pdfs/lumen-siggraph2022-wright.pdf` (199 pages, Wright/Narkowicz/Kelly — delivered by Director, extracted in full). Upgrades brief 12 from "partially verified" to verified. Evidence: direct quotes from the deck.

---

## 1. SURFACE CACHE — the complete recipe (pp. 57–72)

**Why cards:** SDF hits have no UVs/attributes → need UV-less shading. Alternatives scored on a table: UV charts (needs attributes, chart merging), volumetric UVs (thin walls fail), voxel colors/surfels (too low-res for reflections) — **projected cards win on all four axes** (UV-less ✔, thin walls ✔, LOD ✔, high-res ✔). "Cards = uniform rectangular clusters of surfels."

**Card generation (import-time, ~0.2ms for a 1.5M-tri mesh):**
1. Voxelize mesh → axis-aligned surfels: **64 rays per 2D cell** through the object; spawn surfels above a hit threshold; store hit-count as "coverage" + previous ray-hit for visibility
2. Interior surfel cull: 64-ray hemisphere trace per surfel; mostly-backface hits = inside geometry → discard; occlusion from average hit distance
3. **Cluster growth:** random surfel seed → greedily grow by weighting candidates on (distance to cluster bounds) + (squareness/aspect) + (occlusion importance) + (visibility from cluster near-plane); re-grow from centroid; restart until stable
4. **Global optimization:** parallel re-grow all clusters from centroids → remove too-small → insert into gaps → sort by coverage → **top-N become cards**; failure fallback = 6-side cubemap projection
- Freely-oriented cards were TRIED and abandoned: "hard to place and extra flexibility wasn't really worth it" (matches the graveyard post)

**Virtual Surface Cache (pp. 64–66):** two conflicting needs → two page classes:
- **GI pages:** low-res, always-resident, allocated around camera by distance/size, tiny cards culled
- **Reflection pages:** sparse on-demand high-res, allocated from **GPU feedback**: per-ray-hit stochastic page selection → last-used-time update + requested mip → GPU hash table → compacted array → download → CPU maps/unmaps pages (heap by last-used, evict oldest)
- Matrix Awakens scale: 1.5M loaded instances; mirror-like surfaces need cards at *screen pixel density*

## 2. TWO-LEVEL RADIANCE CACHE — the exact resolutions (pp. 146–166)

| Level | Spatial | Directional | Range |
|---|---|---|---|
| Screen probes | **1/16 res** (adaptive downsample) | **8×8** octahedral | first ~2m |
| World probes | **~1/256 res** | **32×32** | beyond 2m |
| Full res | interpolation+integration, temporal filter, Contact AO | — | composite |

- Integration: **shorten screen-probe rays; on miss, interpolate from World cache** (higher directional res catches "small distant window lights the room" — proven by Matrix Awakens Night Mode, emissive-mesh-only lighting)
- **Filter in probe space, not screen space: 3×3 in probe space ≈ 48×48 in screen space** — the noise-reduction economy that makes 1/16-res probing viable
- Probes interpolate "only within the same plane" — plane-aware interpolation limits leaking
- **Caching = fixed cost via GPU priority queue:** carry over needed probes, trace newly-revealed ones, re-trace a fixed count per frame selected from a **GPU priority queue** — "fixed update cost for the whole cache, even though it's operating on variable input" (variable latency instead of variable cost)
- Same architecture became the template for Volumetric Final Gather (translucency GI) + texture-space gather (multi-bounce surface cache) + Lumen Reflections (screen 8×8 enough for glossy; world 32×32 for distant; glossy bottom layers reuse screen cache)

## 3. TRACING TRADEOFFS + REAL BUDGETS (pp. 131–195)

- **Cost/accuracy graph:** Global SDF = fastest/least accurate (needs complement) → Mesh SDF → HZB screen → linear screen → HWRT (accurate, expensive) → HW+hit-lighting "off the graph"
- **PS5 budgets (1080p internal + TSR to 4K):**

| Scene | High (1/16 rpp, Global-SDF-only) | Epic (1/4 rpp) |
|---|---|---|
| Land of Nanite (SWRT) | Surface Cache 0.47 + FG 2.07 + Refl 0.23 = **2.77ms** | 0.93+3.46+0.24 = **4.63ms** |
| Lyra (SWRT) | 0.36+1.65+2.28 = **4.29ms** | 0.66+3.30+4.74 = **8.70ms** |

- "High" mode = **Global SDF only, no Mesh SDF tracing** — the potato lesson: even Epic's *High* tier drops the accurate tracer and lives on the global field + screen traces

## 4. BH DESIGN NOTES (what we adopt / where we differ)

- Adopt: two-level probe resolutions as starting constants (screen 1/16+8×8, world 1/256 + 32×2[unresolved original notation]32 (not a verified design constant)), plane-aware interpolation, probe-space filtering, priority-queue fixed-cost updates, lost-energy-not-leak asymmetry (graveyard post)
- Differ (our G3): world probes traced against **our own SDF without HWRT**; card generation from **BM clusters directly** (we already have clustered geometry with bounds — Lumen re-derives surfels from triangles; our clusters ARE surfel-like already — a real cost advantage: skip Lumen's 64-ray voxelization step)
- The virtual-surface-cache feedback loop is structurally identical to BM's cluster streaming — reinforces G-MAT-1 (one feedback/residency system for both)

## LEDGER UPDATE
- Item 1: hardware-VT PDF ✅ verified (brief 07); **Lumen deck ✅ this file**; remaining: Karis remaining tessellation posts (fetchable).
