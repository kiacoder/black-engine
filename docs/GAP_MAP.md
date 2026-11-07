# 🗺️ BLACK ENGINE — GAP MAP
> The master ranked list of discovered openings. Synthesized 2026-11-07 from four research sweeps
> (`research/01`–`04`). This is the attack plan Phase 1.1+ spikes will be chosen from.
> Every opening: what nobody shipped, why it may be possible now, and the falsifiable test.

**Doctrine reminder (from brief 04):** research-demo numbers on RTX-class cards are NOT GTX 1650
results. Every spike measures on the reference tier first. A 4GB card never offers a full 4GB
budget — OS overhead comes out first.

---

## TIER 1 — Highest conviction (novel × feasible on potato hardware × impact)

### G1. Streaming-first heterogeneous asset scheduler *(from brief 04, rank #1)*
No shipped engine jointly budgets staging + mesh/field/material page residency + CPU-vs-GPU
decompression using deadlines and measured contention. Needs no Work Graphs, no ReBAR — works
on ANY DX12 SM6.0 card. DirectStorage CPU-vs-GPU-decompress choice per workload is unshipped.
**Test:** same content/camera/SSD, compare vs async I/O + fixed decompression. Track load time,
VRAM peak, p95/p99 frame times, missed pages. **Feeds:** memory pillar, potato-first directly.

### G2. Animated/skinned virtual geometry *(brief 01, BM gap #2 — Karis's own unsolved list)*
Nanite is static-only. Deforming cluster DAGs (skinning at cluster level, DAG rebuilds amortized)
has no shipped solution. Killer feature for Lightning (VTuber avatars!) and for games.
**Test:** cluster-level skinning vs rebuild cost vs quality on a deforming mesh at reference tier.

### G3. Tiered GI core: screen-space → SDF-traced DDGI probes → HWRT *(brief 02, BH gap #1)*
One GI architecture spanning from integrated GPUs to RTX cards. DDGI probes traced against SDFs
on GTX 1650-class = no shipping-quality dynamic GI exists on this tier (verified gap).
Epic's 5.8 Lumen Probes pivot validates the direction; our differentiator: SDF-traced probes
without hardware RT + incremental dynamic-SDF maintenance.
**Test:** DDGI probe pass traced vs Global SDF at 1080p on reference tier; quality + ms budget.

### G4. Self-developed temporal upscaler (BU) *(brief 03 verdict)*
Universal substrate (Halton jitter, unjittered MVs, variance-clip history, mip bias) is required
by BM anyway (subpixel LOD hiding). FSR-2-grade shader-based upscaler is the buildable floor,
Article-Zero-clean. Evolution path toward Neural-Chrono Warp.
**Test:** substrate built with Phase 1 renderer; upscaler quality vs FSR 2 on matched scenes.

---

## TIER 2 — Strong candidates (high impact, higher risk)

### G5. Hybrid mesh-volume clusters for aggregate geometry *(brief 01, BM gap #1)*
Karis's #1 unsolved: grass/leaves/hair — per-instance virtualization wastes memory. Hybrid
clusters where volume-like aggregates become implicit/instance-cluster proxies. Unshipped.
**Test:** foliage field at equal visual error vs instanced cluster mesh; memory + ms.

### G6. Hybrid editable sparse SDF assets *(brief 04 rank #2; Claybook = shipped counterexample)*
Raster world + bounded destructible SDF objects (Lightning's interactive stream props!).
Conservative traversal, bounded updates, measured rebuild peaks. Scope: an object class, not
an SDF universe. **Test:** edit set + grazing views vs raster/voxel-brick baselines; p99 frames.

### G7. One cluster-DAG pipeline spanning triangles + gaussians + SDFs *(brief 01, BM gap #3)*
UE ships these as three unrelated systems. One DAG/paging/compression core serving all
representations is unshipped — and it makes G5/G6/splat-backdrop share infrastructure.
**Test:** after G2/G5/G6 spikes exist — measure shared vs separate pipelines.

### G8. HZB-free occlusion culling + vertex prediction compression *(brief 01, BM gaps #5/#8)*
Karis names previous-frame-HZB a top deficiency; prediction-based vertex compression "untapped."
**Test:** culling correctness/fps vs HZB two-pass on reference tier; compression ratio vs ~5.6B/tri.

---

## TIER 3 — Exploratory (measure before believing)

### G9. Static sparse-DAG pages + writable brick overlay *(brief 04)* — destructible shared geometry; measure TOTAL bytes incl. attributes, not node compression alone.
### G10. Bounded neural page decoding → material cache *(brief 04)* — uncertain without Tensor Cores; page-level decoder vs BC streaming, both quality AND full-frame cost.
### G11. Static splat backdrop layer with depth/collision proxies *(brief 04)* — scan-heavy scenes; vs mesh impostors at matched quality.
### G12. Analytic quadric impostors *(brief 04)* — narrow asset classes (pipes, rounded props, particles); novelty must come from fitting/LOD integration.
### G13. Coarse logical CPU+GPU work assignment *(briefs 02/04)* — one job system, device-specific queues, explicit ownership; NOT one physical shared queue (unproven on discrete PCIe GPUs). Feeds Black-Symbiosis as engineering, not marketing.

---

## DEAD-END LEDGER (rules learned the hard way — from brief 04)
- ❌ RTX 3090/A6000/4090 paper numbers = ≠ GTX 1650 measurements. Ever.
- ❌ "Zero-polygon" claims while proxy raster geometry still used — say what it is.
- ❌ Binary DAG compression ≠ whole-scene compression (materials are the hard part).
- ❌ Sampled SDF interpolation is NOT a guaranteed conservative distance bound.
- ❌ Work Graphs: not on GTX 1650 (2024 launch list), not a CPU queue. Capability-detect + fallback.
- ❌ ReBAR = addressing feature, not 36GB unified VRAM. Black-Synapse's "zero-copy 36GB pool"
  stays an **unverified proposal** until a spike measures real tiering behavior.
- ❌ DirectStorage does not always bypass RAM; GPU decompress competes for frame time on slow GPUs.
- ❌ The Armilary spec numbers (Collapse-GI 263 FPS, 3.8B elements, 12.8MB textures) remain
  **aspirational fiction until measured** — per the refuse-don't-fake standard, they never appear
  in any Black Engine doc or README as fact.

---

## SEQUENCE RECOMMENDATION (research-side, Phase 1.1 ordering)
1. **G1** streaming scheduler spike — foundational, feeds every other system
2. **G3** GI tier spike (SDF/DDGI math on CPU first, then compute) — parallel-safe, contract-light
3. **G2** animated virtual geometry spike — the BM crown jewel
4. **G5** foliage hybrid clusters — second BM spike
5. **G4** BU substrate — built alongside the renderer from day one
6. Tier 2/3 openings re-ranked after Tier 1 evidence exists.

> Living document. Each spike verdict (adopted/abandoned/measured) updates this map with numbers.
