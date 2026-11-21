# Black Engine Research 15 — DDGI Internals + Occlusion-Culling Lineage (ledger items #2 & #3)

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

**Research date:** 2026-11-08 · **Researcher:** ZCode fleet (serpkite/ddg-search + RTXGI docs + JCGT) · **Clears ledger items #2 and #3** (brief 13). Evidence rules as prior briefs.

---

## 1. DDGI INTERNALS (JCGT paper + NVIDIA RTXGI SDK docs)

**Paper:** *Dynamic Diffuse Global Illumination with Ray-Traced Irradiance Fields* (McGuire, Mara, Majercik et al., JCGT 2019) — [jcgt.org/published/0008/02/01](https://jcgt.org/published/0008/02/01/) (open access; abstract + [low-res PDF](https://www.jcgt.org/published/0008/02/01/paper-lowres.pdf) indexed this session). Two contributions verbatim: (1) irradiance probes extended with **accurate dynamic occlusion information via a memory-efficient world-space cache of filtered ray-traced distance values**; (2) "a robust filtered irradiance query, using a novel **visibility-aware moment-based interpolant**."

**Implementation reality (NVIDIA RTXGI docs, fully read — [DDGIVolume.md](https://github.com/NVIDIAGameWorks/RTXGI-DDGI/blob/main/docs/DDGIVolume.md)):**
- **Four GPU workloads per frame:** `ProbeBlendingCS` (irradiance+distance update), `ProbeRelocationCS`, `ProbeClassificationCS`, `ReductionCS` (variability)
- **Data layout:** per-volume **octahedral texture arrays** — irradiance array + **distance array** (the leak-killer: probes store filtered ray distance, so the sampler knows a wall is 10cm behind the probe) + probe-state array; **octahedral border texels are re-updated every blend** (stitching so bilinear sampling never crosses probes wrongly)
- **Irradiance encoding: exponential gamma 5.0** ("moves stored irradiance into non-linear space closer to human perception, allowing smaller texture format"; gamma=1 requires F32x4 or quality drops)
- **Probe relocation:** probes whose position is inside geometry (or too close) are offset along the **negative mean ray direction** (weighted by hits) — the "probe never lives inside a wall" trick; **probe classification:** each probe marked INACTIVE/UNCHECKED/CONES/CONES+RELOCATION by variability stats — **inactive probes cost zero rays**
- **Variability reduction:** per-probe radiance variance tracked to decide which probes need updates → fixed-cost update budget (same shape as Lumen's GPU priority queue — the pattern is universal)
- **Scrolling volume:** probe grid scrolls with the camera and wraps — world-space stability without world-size memory

**SDF-adaptation note for BH (our G3 delta):** DDGI's design assumes hardware RT for the probe rays. Our substitution points are clean: probe rays trace the Global SDF (cheap, approximate) + Mesh-SDF-accurate second tier on demand; the distance array gets SDF-traced distance instead of RT distance (works identically — it's just filtered ray-hit distance); relocation uses SDF sign at probe position (even cheaper than ray means). **Every DDGI mechanism survives the SDF substitution on paper — that's the strongest de-risking G3 has gotten yet.** Rohacek 2022 ([CESCG](https://cescg.org/wp-content/uploads/2022/04/Rohacek-Improving-Probes-in-Dynamic-Diffuse-Global-Illumination.pdf)) additionally improves probe *placement* (scrolling adaptation, backface handling) — banked for the BH spike.

---

## 2. OCCLUSION CULLING LINEAGE (ledger #3)

**The two-pass HZB method (Nanite's approach, standard):** pass 1 rasters main-view depth at low res → builds Hi-Z pyramid; pass 2 tests cluster boxes against **previous frame's** pyramid; culling happens with one frame of latency. Nanite's known deficiency (Karis): "HZB is one frame stale; LOD changes/new occluders appear late" (briefs 01/11).

**Beyond it — the lineage we can raid (banked from HPG/poster/community sources):**
- **Rasterized Occlusion Culling (ROC)** (Hoobler-era / [Lee HPG 2020 poster](https://www.highperformancegraphics.org/posters20/04_lee_iterative_occlusion_culling_abstract.pdf)): **mark visible objects during main rasterization** via early-Z + unordered buffer writes; no readback (indirect multidraw); zero-latency for *this* frame's occluders — the anti-HZB: instead of testing boxes against depth, harvest depth as it happens. Cost: extra atomics in the main pass.
- **Iterative GPU culling with BVH** (HPG 2020): repeated traverse-then-cull cycles on GPU within one frame — converges toward true visibility without CPU; latency cost = multiple passes.
- **Hybrid coarse-CS + fine-raster** ([Display/ScienceDirect 2023](https://www.sciencedirect.com/science/article/abs/pii/S014193822300166X)): compute-shader coarse HZB test, then fine raster-verification only for ambiguous boxes — "GPU-friendly hybrid."
- **Static-scene heritage** nobody ships on GPU: Potree/occlusion **precomputed visibility for static worlds** (beam trees, PVS lineage) — irrelevant for dynamic scenes but relevant for our static-terrain regime.
- Community implementations (deepraster articles, ferri.dev, Medium write-ups) confirm the standard recipe shape: pyramid build (reduction with min/max per level) → box reprojection → conservative depth test → indirect counts.

**BM implication (updates G8):** the "HZB-free" opening splits into three testable candidates: (a) ROC-style *harvest* culling riding BM's own vis-buffer raster (zero extra passes, one-frame-fresh results, atomics cost — **nobody has published this for a cluster-DAG pipeline**, closest is ROC for draw-level); (b) iterative BVH cull (cost predictable, latency 1-frame internal); (c) hybrid CS+raster verification. BM's persistent-threads-free design (brief 11) makes multipass (b) safe; (a) is the novel bet.

---

## LEDGER UPDATE
- ✅ #2 DDGI internals — this brief (paper low-res PDF indexed; full JCGT PDF fetch still possible for math appendix)
- ✅ #3 occlusion-culling lineage — this brief
- Still open: #1 remainder (Karis posts 5–8 fetchable), #4 VM page tables, #5 light grids, #6 PSO/permutation management, #7 editor-UX research, #8 animation internals, #9 DirectStorage/.bsx design, #10 Armilary pre-checks
