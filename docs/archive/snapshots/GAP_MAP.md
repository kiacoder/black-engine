# 🗺️ BLACK ENGINE — GAP MAP
> Historical research/roadmap synthesis, created 2026-11-07 from four research sweeps (`research/01`–`04`). It ranks hypotheses and falsifiable spike ideas; it is not the current implementation/status ledger. For current delivered features and verification, see [`CURRENT_STATUS.md`](../../CURRENT_STATUS.md); for active tasks see [`BACKEND_OPEN_TASKS.md`](../../BACKEND_OPEN_TASKS.md). Do not interpret “unshipped” claims below as refreshed after this date.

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

### G-CHAR-1. CPU-first VTuber control bus *(brief 06, rank #1 — most product-aligned opening)*
Webcam 720p → MediaPipe CPU face controls (478 landmarks / 52 blendshapes, CPU execution path proven) → selected smoothed subset (head pose, blink, brows, eye aim, jaw/smile) → **precomputed viseme timing from known TTS text** (Black-Echo knows its own script!) + live audio-visemes only for user mic → confidence/smoothing → render. Audio2Face-3D excluded (needs CUDA 12.8+/TensorRT/4GB competing with our renderer); MetaHuman excluded (16 cores + RTX 3070 editor tier). **Test:** 10-min end-to-end run incl. OBS; measure inference p50/p95, audio-to-mouth delay, missed frames; fallback = jaw envelope.

### G-CHAR-2. Seven-quill hybrid secondary motion *(brief 06)*
Authored rest/pose + velocity skinning (Rohmer 2021) **only on quills** — full-mesh velocity skinning doubles cost (150K tris: 3.9→8.0ms on Quadro P3200), but 7 quills = few hundred verts ≈ free. Alternative: 7×(2-4)-point verlet/XPBD chains, capsule contacts at head/shoulders, teleport reset. Proposed budget <0.2ms CPU (test target). **Test:** idle/turn/jump/teleport comparisons, authored vs velocity-skin vs chains.

### G-CHAR-3. Selective DQS skinning *(brief 06)*
LBS default; DQS only where candy-wrapper collapse is visible (neck, jaw, quill roots) — 2007 evidence: 0.32→0.39ms (GeForce 6600 GT, 54 joints), ~20% cost for artifact removal, 8 floats/joint vs 12. DQS cannot do scale/shear — armor stays LBS. **Test:** mascot extreme poses, 4/8 influences, total skin+render ms.

### G-CHAR-4. Analytic IK before full-body *(brief 06)*
Two-bone IK (hands/feet), head aim, optional low-iteration FBIK for balance only. FABRIK's "10×/1000×" ratios are study-specific, not budgets. **Stop:** if solve fights base animation or costs > quality gain.

### G-CHAR-5. Motion matching only when earned *(brief 06)*
Mascot talks: idle/listen/turn/gesture → small authored state graph likely wins. Learned MM compresses 590MB→17MB (70×) but publishes NO inference timing. Revisit if locomotion repertoire grows.

---

## BR — PHYSICS OPENINGS (brief 05)

### G-BR-1. Streaming-safe low-stall CPU physics *(brief 05 rank #1 — Jolt lesson: integration beats solver math)*
Layered static/dynamic broadphase (Jolt: four-way AABB quadtree for 4-wide SIMD), conservative AABB widening (queries never miss, atomically widened ancestors rebuilt later), batched insertions (one-at-a-time degenerates the tree), island building via compare-exchange union-find w/ deterministic min-index roots (0.07μs/call, single-thread −80%), island sleeping, background body creation, lock-free concurrent read-only queries. Guerrilla evidence: 20K bodies/28 tiles, main-thread stalls 5-10ms → Jolt shipped 3.3ms/21ms-spike → 2.1ms/10ms-spike, memory −25%. **Test:** streamed scene (~20K mixed bodies, ragdolls, concurrent raycasts, add/remove bursts) vs Jolt baseline, same assets/tick; p50/p95/p99 + stall tracking. **Stop:** if not measurably better than tuned Jolt.

### G-BR-2. Bond-graph destruction + deferred debris materialization *(brief 05 rank #2)*
Pre-authored fracture with bond/support graph carrying structural damage (Blast stress model: tension/compression/shear thresholds); **only separated components exceeding size/energy thresholds spawn rigid bodies**; small debris instanced/pooled, sleeps, coalesces back to static clusters. Scope stress-propagation where break position matters. Evidence: APEX/Chaos ship authored fracture; Blast graph-reduction experimental; Smash Hit = 5-plane procedural cuts (3 solver runs cap); no one ships real stress-fracture → opening. **Test:** impulse collapse scenarios vs authored-only + per-fragment baselines; track spawned body count, broadphase pairs, p99, network command bytes. **Stop:** if break location no better than simple bond thresholds or body count/p99 unbounded.

### G-BR-3. Small-step XPBD secondary/cloth with force extraction *(brief 05 rank #3)*
XPBD compliant constraints; **more small substeps beats more iterations at equal cost** (150K-particle cloth: 12.4ms one-substep-30-iter vs 13.5ms 30×1-iter substeps, better stiffness); expose Lagrange multipliers as force estimates to breakable joints/bonds (the BR bridge). Start 5-20K verts, 1-8 substeps, CPU SIMD. **Stop:** if p95 > ~2ms/tick target or quality indistinguishable from tuned PBD.

### G-BR-4. Deterministic edit-command log + float-state correction *(brief 05 rank #4)*
Teardown lesson: replicate **ordered fixed-point commands** (cut/reassign/reconnect) ~1Mbit/client, sync rigid transforms eventually-consistently; determinism only where cost buys something (Jolt: conditional float determinism = same binary + /fp:precise + controlled FPU; NOT fixed-point everywhere). **Test:** seeded blast replay, state-hash comparison across builds; event bytes vs snapshots.

### G-BR-5. Hybrid broadphase dispatcher *(brief 05 rank #5)*
Tree for variable-size/queries/streaming + grid/SAP for homogeneous debris clusters, deterministic pair ordering. GPU Gems 8800 GTX: 30,720 objects @79fps, 450M pairs → ~203K, "26×" vs 2007 CPU (era-specific). **Stop:** if selection overhead outweighs single broadphase.

### G-BR-6. GPU physics tier — conditional only *(brief 05 rank #6)*
Massive homogeneous secondary effects only (3K-30K objects / one cloth, GPU-resident). PhysX's own docs: CCD, triggers, contact modification, joint projection STAY CPU. GTX 1650 4GB + transfer/sync costs are the gate. **Stop:** if full-frame p95 worsens or CPU already meets tick.



---

## MAT / LIGHT OPENINGS (briefs 07/08)

### G-MAT-1. Unified residency brain: geometry + texture pages *(brief 07, rank #1 — extends G1)*
Hardware sparse-VT's documented weakness (Richermoz 2025: fast sampling, "totally underperforms in tile management"; up to 100ms/1000 binds, ~300× driver disparity; NV/AMD Windows "not commercially usable") + Nanite paging = one scheduler owning cluster pages AND texture tiles. User-managed tile-map API is the paper's proposed direction. **GigaVoxels DP correction (brief 16):** DP paper is about CUDA on-demand voxel-brick GENERATION (not sparse-texture tile binding); use as scheduler/occupancy case study only, not proof the texture-page idea is solved. **Stop:** if no win vs two independent systems.
### G-MAT-2. BM-native OIT riding the vis-buffer dispatch *(brief 07)*
Moment-based OIT accumulation inside BM's raster dispatch, shared buffers — vs standalone WBOIT/MBOIT passes. **Stop:** if separate-pass wins.
### G-LIGHT-1. Screen→SDF specular chain *(brief 08, rank #1)*
SSR → BH SDF trace → cubemap → HWRT. SSR reflects the "photo" (disocclusion seams are physical); the SDF knows off-screen geometry. Unshipped on potato tier. **Stop:** if >~1ms or quality indistinguishable.
### G-LIGHT-2. RIS direct lights with SDF shadow rays *(brief 08, rank #2 — high risk, behind G3)*
MegaLights-class stochastic direct lighting (proven: >190 lights, 5× vs deferred per ARM 2026; useless below ~5 overlapping lights) with shadow rays vs SDF — shadow-map-free tier. **Stop:** if SDF shadow rays too slow at 1650 or variance unmanageable.

## SHADOWS / TERRAIN OPENINGS (brief 09)

### G-SHAD-1. Analytic-quadric character SDF *(brief 09, rank #2)*
Lightning's rigid armor = exact closed-form quadric SDFs blended into BH's field → character shadows/AO with ZERO field regeneration (UE skips DF shadows for deforming characters; we have rigid robot parts — the loophole). **Stop:** blending artifacts or >0.5ms.
### G-SHAD-2. VSM-lite fallback tier with invalidation budgets *(brief 09, rank #3)*
Evidence: fully invalidated local VSM ≈ 0.4–0.8ms/light. G1 scheduler owns shadow pages; SDF shadows are the shared foundation, VSM the fallback — not UE's order. **Stop:** cache misses dominate.
### G-TERR-1. Terrain-as-BM-clusters: one representation, three consumers *(brief 09, rank #1)*
Terrain = BM clusters (render) + BH SDF (light) + BR proxies (collide) + G-BR-4 edit commands (destruct). UE keeps Landscape/Nanite separate; nobody ships the unified claim. **Test:** dig-cave demo, per-consumer update cost. **Stop:** if updates cost >3× separate systems.

## AUDIO / VFX OPENINGS (brief 10 — thinner-evidenced, re-verify before spikes)

### G-AUD-1. Zero-copy audio fabric *(brief 10, rank #1)*
WASAPI ring as single destination; TTS streams tokens→synth→ring with no file passes; buffers timestamped for G-CHAR-1 viseme sync. BE target <80ms latency = design goal. **Stop:** >100ms or CPU budget blown.
### G-AUD-2. SDF-occluded spatial audio *(brief 10)*
Per-source SDF raycast occlusion + HRTF binaural (open MIT HRTF datasets; Steam Audio excluded — license). **Stop:** 32+ sources break budget.
### G-VFX-1. Particles as BM/BH clients *(brief 10)*
SDF collision queries + BH probe lighting + sort-free additive tier; energy-archetype fixed-function model (no graph editor — anti-pillar). **Stop:** SDF queries dominate frame at 1M particles.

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

### Physics & character dead ends *(briefs 05/06)*
- ❌ Building "a new Jolt/PhysX" before benchmarking integration/stalls/broadphase — HFW's win was concurrency, not solver math.
- ❌ Fixed-point everywhere for determinism; only discrete edit commands (Teardown) earn fixed-point.
- ❌ "GPU physics is faster": count copies, CPU-fallback pairs (PhysX keeps CCD/triggers/contact-mod on CPU), sync, render contention.
- ❌ GPU Gems "26×" broadphase = vs a 2007 CPU; 3090 cloth research = 4.8 fps at 340K verts.
- ❌ Fracturing everything into uncapped rigid chunks — debris eats broadphase/render/shadows/network together.
- ❌ Calling pre-fractured Voronoi "runtime physical fracture" — label honestly.
- ❌ XPBD timestep-independent stiffness ≠ timestep-independent accuracy; substeps cost linearly.
- ❌ "KilliInstability" / "Mechdyne cloth solver" — unverified names, do not cite as prior art.
- ❌ 52 blendshapes ≠ a face rig; MediaPipe "real-time on mobile" ≠ Windows-laptop timing measured.
- ❌ Audio2Face-3D on the reference tier (CUDA 12.8+/TensorRT + 4GB VRAM competes with our renderer); MetaHuman tier = 16 cores + RTX 3070.
- ❌ DQS is NOT faster than LBS (~20% slower, buys artifact removal); velocity skinning on the full mesh doubles skin cost (150K tris: 3.9→8.0ms) — quills only.
- ❌ Learned motion matching "70×" is storage compression, not runtime speedup — no inference timing published.
- ❌ FABRIK "10×/1000×" = study-specific ratios, not budgets.

---

## SEQUENCE RECOMMENDATION (research-side, Phase 1.1 ordering)
1. **G1** streaming scheduler spike — foundational, feeds every other system
2. **G3** GI tier spike (SDF/DDGI math on CPU first, then compute) — parallel-safe, contract-light
3. **G2** animated virtual geometry spike — the BM crown jewel
4. **G5** foliage hybrid clusters — second BM spike
5. **G4** BU substrate — built alongside the renderer from day one
6. **G-BR-1** physics architecture spike (broadphase/islands/budgets vs Jolt baseline) — before any BR invention
7. **G-CHAR-1** VTuber control bus — highest product value; lives in Blackstream's Black-Track but the measurement protocol is shared
8. Tier 2/3 + BR/CHAR openings re-ranked after Tier 1 evidence exists.

## EVALUATION PROTOCOL *(mandatory in every spike report — from briefs 04/05)*
Disclose exact GPU variant, OS/driver, CPU, RAM, PCIe, SSD, scene, resolution, quality, warm/cold state.
Capture: GPU pass times, full-frame p50/p95/p99, CPU time, VRAM resident/peak, transient allocations,
data transfer, image/temporal error. Multiple camera paths/edits/lighting changes. FPS derived from
the SAME timing scope as frame time. A 4GB board never offers a full 4GB budget — OS overhead first.

> Living document. Each spike verdict (adopted/abandoned/measured) updates this map with numbers.
