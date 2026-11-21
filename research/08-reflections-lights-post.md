# Black Engine Research 08 — Reflections, Many-Lights & Post-Processing/AA

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

**Research date:** 2026-11-07 · **Researcher:** ZCode fleet (serpkite primary) · **Scope:** specular reflections fallback chains, many-light direct lighting, deferred/forward+ architecture, TAA/post stack. Reference tier GTX 1650-class.
**Evidence rules:** identical to briefs 01–07. Note: TAA search results degraded to junk this session — TAA specifics lean on brief 03's banked substrate findings + standard lineage; marked where fresh verification is missing.

---

## 1. SPECULAR REFLECTIONS: THE FALLBACK CHAIN

**Proven.**
- **SSR lineage:** Karis *Stochastic Screen-Space Reflections* (SIGGRAPH 2015) established hi-Z march + stochastic sampling + spatial/temporal denoise as the production SSR recipe. AMD's FidelityFX **SSSR** is the open-reference implementation; engineering notes ([Interplay of Light, 2022](https://interplayoflight.wordpress.com/2022/09/28/notes-on-screenspace-reflections-with-fidelityfx-sssr/)) show its shape: **tile classification pass first (0.17ms) → only roughness-relevant pixels trace → depth buffer hierarchical march**. That classification-then-trace pattern is the potato-tier lever: don't march where reflections don't matter.
- **Hybrid chains ship everywhere:** AMD FidelityFX **Hybrid Stochastic Reflections** combines SSSR + HWRT ([GPUOpen sample](https://gpuopen.com/)); parallax-correct cubemaps as the off-screen fallback are standard engine practice; Unity HDRP users report probes frequently beat SSR in practice (community, 2022).
- **The physical gap between SSR and RT:** SSR reflects the *photo* of the scene, RT reflects the *scene* ([Interplay of Light, 2019](https://interplayoflight.wordpress.com/2019/09/07/hybrid-screen-space-reflections/)) — the fallback seam (disocclusion at screen edges, incorrect reflection ray behind depth) is the perpetual artifact every engine manages with fade/blend windows.

**Engineering read for BE (BH-support):** our BH architecture (brief 02/Gap Map G3) gives us a fallback SSR *doesn't* have: **SDF tracing**. Standard chains are screen-space → cubemap → HWRT. Ours can be screen-space → **SDF** (no disocclusion — the SDF has off-screen geometry) → cubemap for view-dependent detail → HWRT tier. A screen→SDF specular chain on a 1650 is unshipped — SDFGI engines (Godot SDFGI) don't do per-pixel specular, and Lumen's specular needs HWRT or screen traces. **Testable opening, rides BH's existing SDF.**

---

## 2. MANY LIGHTS: MEGALIGHTS CHANGES THE RULES

**Proven.**
- **MegaLights** (UE 5.5+, SIGGRAPH 2025 paper "[Stochastic Direct Lighting](https://advances.realtimerendering.com/s2025/content/MegaLights_Stochastic_Direct_Lighting_2025.pdf)"): fixed ray count per pixel, **importance-sampling the light set (RIS)** instead of per-light passes/shadow maps; handles "100s of moving lights" that "completely break any caching schemes" (paper's own words). ARM reports **>190 dynamic shadow-casting lights at 5× traditional deferred on mobile** ([ARM blog, 2026](https://developer.arm.com/community/)). Direct lighting only — pairs with GI, doesn't replace it.
- **Honest limits (community, 2024–2026):** few overlapping lights (4–5 in view) = **no win** — it's a many-light tool; variance/noise management needs temporal accumulation; shadow cost is the driver ([MegaLights feedback thread](https://forums.unrealengine.com/t/megalights-feedback-thread/), [strayspark budget analysis](https://www.strayspark.studio/blog/megalights-performance-budget-ue5-8)).
- **Prior architecture:** tiled/clustered deferred (Olsson 2012) + Forward+ (Harada 2012) remain the standard for bounded light counts; UE default is still deferred per-light with virtual shadow maps.

**Engineering read for BE:** stochastic direct lighting is *sample-based* — meaning it composes naturally with a **software-traceable scene (BM clusters / BH SDF)**: shadow rays traced against SDF instead of shadow-map pages. "ReSTIR-GI with an SDF tracer was unexplored" (brief 02); the same holds for **RIS direct lights with SDF shadow rays on a 1650** — that's a concrete BH invention candidate: no shadow-map system at all for the stochastic tier, shadow maps only as the potato fallback tier (inverted from UE). High risk, high differentiation — park behind G3.

---

## 3. DEFERRED / FORWARD+ ARCHITECTURE

**Proven.** Deferred = G-buffer + per-light passes; Forward+ = tiled light lists in a forward pass; mobile-optimized forward paths are standard (Epic mobile renderer). For BM specifically: Nanite's visibility buffer IS a deferred architecture (deferred material resolve, brief 01) — Black inherits that. Decision for BE: **deferred-by-default via vis buffer** (matches BM), forward tier only if translucency/MSAA demands arrive. No novelty claim; a contract decision to record in Phase 1.0.

---

## 4. TAA / POST STACK

**Proven (partly from banked briefs).**
- TAA lineage: Karis *High-Quality Temporal Supersampling* (2014) → variance-clipping history rejection → modern engines; ghosting mitigation is an active research niche ([Tampere "Robust Ghosting Mitigation"](https://trepo.tuni.fi/)); UE TSR is the best public production reference (brief 03: study, license-locked).
- **This session's TAA search degraded to junk results — fresh 2024–2026 TAA sources NOT verified this round.** The stack's foundations (Halton jitter, unjittered MVs, variance clip, neighborhood clamp) are stable knowledge from briefs 03/04 and the BU substrate plan (G4).
- Tone mapping: ACES-fit lineage (Narkowicz 2015 fit; Hill/Reinhard industry variants) — trivially cheap, no gap. Bloom/exposure/DoF: commodity. **The BU substrate (G4) IS the post-stack plan; nothing new to research here until BU spikes.**

---

## RANKED OPENINGS (reflections / lights / post)

| Rank | Opening | Test | Stop |
|---|---|---|---|
| 1 | **Screen→SDF specular chain** (SSR → BH SDF trace → cubemap → HWRT; no disocclusion seam on potato tier) | Reflective scene: SDF-spec vs SSR+cubemap on quality metrics (seam artifacts, off-screen correctness) + full-frame ms on reference tier | If SDF specular exceeds ~1ms or quality indistinguishable |
| 2 | **RIS direct lights with SDF shadow rays** (stochastic many-lights, shadow-map-free on the SDF tier) | 50–200 dynamic lights scene vs clustered-deferred + VSM; noise/stability + p95/p99 | If SDF shadow rays too slow at 1650 or variance unmanageable |
| 3 | **Tile-classification-first SSR** (SSSR pattern adopted for BU/BH; only trace where roughness matters) | Straight port + measure; low risk | Commodity — no stop needed, just budget check |
| 4 | Deferred-vis-buffer-by-default contract (Phase 1.0 decision, no spike) | — | — |

## DEAD ENDS TO AVOID
- ❌ MegaLights for few lights — 4–5 overlapping lights = no win; it's a many-light tool.
- ❌ Expecting MegaLights to replace GI — direct lighting only (paper's own statement).
- ❌ Per-pixel linked lists / unbounded reflections on 4GB.
- ❌ Treating SSR as complete reflections — disocclusion seams are physical (photo-vs-scene gap); a chain is mandatory.
- ❌ HWRT-only reflection designs on a 1650 — no RT cores.
- ❌ Believing TAA specifics from this session's degraded search — re-verify any fresh TAA claim before relying on it.
- ❌ Adding post passes "because engines have them" — each is a full-screen bandwidth tax on potato tier; ship the minimum set.
