# Black Engine Research 12 — Lumen Deep Dive (update talks, surface cache internals, probe evolution)

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

**Research date:** 2026-11-07 · **Researcher:** ZCode fleet (serpkite primary) · **Extends brief 02** with: SIGGRAPH 2022 Lumen update (Wright et al.), the final-gather evolution to Irradiance Field Gather (5.8), AMD GI-1.0 two-level radiance caching, on-surface caches (Tatzgern 2024), Narkowicz's discarded-techniques history. Reference tier GTX 1650-class. Evidence rules as briefs 01–11.

---

## 1. THE 2022 UPDATE (SIGGRAPH 2022, Wright et al. — [PDF](https://advances.realtimerendering.com/s2022/SIGGRAPH2022-Advances-Lumen-Wright%20et%20al.pdf))

Banked via indexed content this session (full PDF pull pending; treat details as **partially verified** until fetched):
- **Multi-bounce by surface-cache self-reading:** "We'll do a gather from the surface cache, which will read from itself, and each update we'll propagate another bounce of indirect lighting" — bounces are *temporal propagation*, not more rays. That's the core trick: bounce N+1 is free of extra tracing; it costs cache-update latency (light "flows" over ~frames).
- The update covers: surface cache build improvements, final-gather performance work, hardware-ray-tracing-mode details.

## 2. FINAL GATHER EVOLUTION → IRRADIANCE FIELD GATHER (5.8)

**Proven.**
- Original: **screen-space probe final gather** — octahedral radiance probes placed around pixels in screen space, informed by screen traces + surface cache; biases documented in brief 02 (disocclusion, off-screen emitters).
- 5.8's **Irradiance Field Gather** = the low-end pivot: "**places World Space Radiance Cache probes around pixels, pre-calculates their irradiance, and interpolates to pixels with probe occlusion**" ([Epic Lumen Performance Guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-performance-guide-for-unreal-engine)); community testing confirms it's "intended for lower-end devices" (UE forums, 2026: probe-update GPU cost + clipmap-bias leak fixes are the active work items).
- This is Epic **converging on DDGI-family architecture** (brief 02's G3 direction) — world-space probes + occlusion handling — from the screen-space side. Our thesis (probe-based tiered GI is the potato representation) is now Epic's own shipping direction. The remaining delta for BH: **trace probes against SDFs without hardware RT**, and incremental dynamic-SDF maintenance (G3's falsifiable test).

## 3. THE STATE OF THE ART AROUND LUMEN (brief 02 §4 deepened)

- **AMD GI-1.0** ([GPUOpen](https://gpuopen.com/)): two-level radiance caching — screen-level probes reconstructed from depth-buffer positions/normals + world-level cache; the second level catches what screen-space misses. Confirms the industry's settled shape: **screen cache (sharp, cheap, biased) + world cache (stable, costlier) + temporal filtering**.
- **Tatzgern 2024, on-surface radiance caches** ([TU Graz PDF](https://tugraz.elsevierpure.com/files/92345598/3675382.pdf)): fixes Lumen screen-probe biases by caching radiance *on surfaces* instead of in screen space — the 2024 answer to disocclusion. Research-grade; feasibility on 1650 **unverified**.
- **Narkowicz, "Journey to Lumen"** ([blog](https://knarkowicz.wordpress.com/2022/08/18/journey-to-lumen/)): The Coalition's discarded techniques — including SSGI variants, voxel approaches, and why screen+surface-cache won. **A dead-end ledger written by the people who tried them** — pull the full post before designing BH's fallback tiers; their graveyard is our shortcut.

## 4. WHAT THIS MEANS FOR BH (design synthesis)

1. **BH's target architecture is now de-risked:** the industry converged on (screen traces) + (world-space probes, occlusion-aware) + (surface/world radiance cache with temporal propagation for bounces) + (SDF for tracing). BH's differentiation must be: **SDF-traced probes (no HWRT) at 1650-class** + the shared-structure doctrine (one SDF for render/light/shadow/audio/collision).
2. **Bounce cost = cache latency, not rays.** BH's surface-cache update policy is a *scheduling* problem (G1's domain), not a tracing problem. Multi-bounce quality on potato tier = update-rate budgeting.
3. **The leak war is won with probe relocation/occlusion** (DDGI depth-moments; Epic's clipmap bias) — budget for it explicitly, it's where probe GI implementations die.
4. **Fallback tiers already exist in Epic's own roadmap:** Lumen Probes/Lite (5.8) for Switch-2-class — our G3 test must beat *that* on the 1650, not just "no GI."

## DEAD ENDS / CAUTIONS ADDED
- ❌ Screen-space-probe-only GI (Lumen 2021 form) — disocclusion biases are structural; world-space component mandatory.
- ❌ Expecting instant multi-bounce — it's temporal propagation; fast-moving lights leak through cache latency.
- ❌ Re-deriving The Coalition's discarded techniques — read their graveyard first (Narkowicz post; full fetch pending).
- ❌ Trusting SIGGRAPH 2022 details from indexed snippets — full PDF fetch still owed (mark: partial).
