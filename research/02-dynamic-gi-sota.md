# Black Engine Research — 02: Real-Time Dynamic Global Illumination, State of the Art (Low-End Focus)

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

Date: 2026-11-07. Compiled for Black Engine / Black-Horizon. Web research; every claim linked where possible. Unverified/community-reported claims are marked **[unverified]**.

---

## 1. Lumen (UE5) — the production reference

### 1.1 Architecture (Karis, SIGGRAPH 2021 "Lumen: Real-time Global Illumination in Unreal Engine 5"; Wright et al., SIGGRAPH 2022 deep dive)

Lumen is a fully dynamic GI + reflections system built from these layers:

- **Screen traces first**: rays traced against the depth/color buffer; cheap and matches visible geometry exactly; falls back to world-space tracing when the ray leaves screen or hits a mismatch. ([Lumen Technical Details docs](https://dev.epicgames.com/documentation/unreal-engine/lumen-technical-details-in-unreal-engine))
- **Software ray tracing (SDF)**: per-mesh signed distance fields streamed in an atlas, merged into a **Global Distance Field**; per-mesh SDF used for the first ~2 m of a ray for accuracy, GDF for the rest. Runs on any SM6 GPU (docs: "requires an NVIDIA GeForce GTX-1070 or higher card"). Two modes: Detail Tracing (per-mesh, very expensive with kitbashed scenes) and Global Tracing (default, fastest).
- **Surface Cache / Radiance Atlas**: an automatic reparameterization of nearby scene surfaces. Meshes get offline-generated "Cards" (capture positions, default 12/mesh) that capture material properties; Lumen re-rasterizes these captures (accelerated by Nanite multi-view rasterization) and amortizes direct/indirect relighting over frames. Ray hits look up lighting here instead of intersecting triangles. Skeletal meshes get 6 crude cards around the pre-skinned bounding box — notably poor coverage.
- **Final gather (radiance caching)**: Karis's "Radiance Caching for Real-Time Global Illumination" talk — screen-space probes (flat 8x8 probe grid with adaptive depths storing octahedral irradiance from surface cache), short ray tracing for probes, world-space radiance cache providing distant lighting, then interpolation to pixels. Card structure, Screen Probes, Short Rays, and Surface Cache sections are in the 2022 deck ([SIGGRAPH2022-Advances-Lumen-Wright et al.pdf](https://advances.realtimerendering.com/s2022/SIGGRAPH2022-Advances-Lumen-Wright%20et%20al.pdf)).
- **Hardware ray tracing** alternative: traces triangles (incl. Nanite fallback meshes), optional **Hit Lighting** at the ray hit instead of surface cache; needs RTX-2000+/RX-6000+ per docs.
- **Far Field**: HWRT extension to 1 km via HLOD (r.LumenScene.FarField).

### 1.2 Published numbers / targets (Epic docs)

- Primary target: open worlds at **60 FPS on "next-gen" consoles** (PS5, Xbox Series, Switch 2) — engine High scalability preset.
- Secondary: indoor at 30 FPS; Epic preset ≈ **8 ms for GI+reflections at 1080p internal res** on next-gen consoles.
- Software RT floor: SM6 + DX12/Vulkan, GTX 1070-class. HWRT floor: RTX 2000 / RX 6000.
- Explicitly **not supported** on PS4/Xbox One; legacy platforms are told to use Distance Field AO. VR: officially poor fit. Forward shading: unsupported.
- Software RT limitations: static/modular geometry workflows, walls ≥10 cm, no WPO, distance-field quality issues cause leaks, Lumen Scene covers 200 m (to 800 m via settings).

### 1.3 Low-end evolution: Irradiance Field Gather / Lumen Probes / Lumen Lite (2025-2026)

- **"Irradiance Field Gather"** was added as an experimental cheaper final gather (console var `r.Lumen.IrradianceFieldGather`): world-space radiance-cache probes pre-bake irradiance and pixels interpolate from them — replacing the per-pixel screen-probe gather. It is a probe-based final gather, not a full Lumen replacement. (Mentioned in [Lumen Performance Guide](https://dev.epicgames.com/documentation/unreal-engine/lumen-performance-guide-in-unreal-engine); community tests: ["New Lumen Irradiance Field Gather testing - UE5.8"](https://www.youtube.com/watch?v=KRo9OAVa0hE) — described by the tester as a "low-end final gather method".)
- A "Lumen Irradiance Cache" commit landed in ue5-main (2024) described as "probe-based Lumen for lower end" — community footage: [Dylan Browne clip](https://www.youtube.com/watch?v=TkLmUPJvhsU).
- **UE 5.8 ships "Lumen Probes"** (plus a "Lumen Probe Occlusion" feature and **"Lumen Lite"**, community-reported as roughly **2x faster** Lumen for lower-end targets; e.g. ["UE 5.8 Lumen Probes — Is It Really 2x Faster?"](https://www.youtube.com/watch?v=5-slxc7saNc), ["UE 5.8 Lumen Lite: Lumen at Twice the Performance?"](https://www.youtube.com/watch?v=rNwtUDdJsjc), [UE 5.8 overview covering Lumen Probe Occlusion](https://www.youtube.com/watch?v=5d6mZNA_5sg)). **[unverified numbers]**: these are content-creator measurements, not Epic benchmarks; the official 5.8 release notes and docs I fetched confirm the features exist on the 5.8 docs build, and the 5.8 docs add **Switch 2** and **Android Vulkan (mobile renderer)** to Lumen's supported platforms.
- A "LumenRef" experimental mode has also appeared on UE6-main. **[unverified]** ([clip](https://www.youtube.com/watch?v=mmUyBfQ3Qgo))

**Why it matters:** Epic itself, after 4 years of shipping Lumen, converged back onto the **probe/irradiance-field** model for the low end — validation that world-space irradiance probing is the cheapest credible dynamic-GI representation.

**Open gaps (Lumen):** surface cache authoring fragility (cards, pink-coverage debug, single-mesh interiors unsupported); probe-based mode quality tradeoffs not yet documented with benchmarks; screen-trace/Lumen-Scene mismatch is managed with per-project art direction controls; no official portable-GPU (GTX 1650-class) budget numbers from Epic.

---

## 2. Probe-based GI research lineage

- **Irradiance probes** (point-based octahedral/SH probes) descend from Krivanek et al. radiance caching (2005) and Ritschel et al.
- **DDGI — Dynamic Diffuse Global Illumination** (Majercik, McGuire et al., NVIDIA; JCGT 2019, updated I3D 2020). ([NVIDIA page](https://research.nvidia.com/publication/2021-06_deep-g-buffers-stable-global-illumination-approximation) / paper [jcgt.org 0008/02/01](https://jcgt.org/published/0008/02/01/)). 3D grid of probes, each storing irradiance on an **octahedral map** plus a **depth-moment octahedral map** for a three-ray visibility test against light leaks; temporal EMA blending; **probe relocation** for a camera-following grid; multiple bounces; no precomputation. Reported ~4 ms at 1080p on RTX 2080-class for the probe update pass (paper figure; **[unverified]** exact figure — commonly cited range 3-6 ms). Limitations: residual leaking, spatial resolution of the grid, memory footprint, ghosting.
- Related NVIDIA lineage: **Deep G-Buffers for Stable GI Approximation** (Mara, McGuire et al. 2016, [PDF](https://research.nvidia.com/sites/default/files/pubs/2016-06_Deep-G-Buffers-for/Mara2016DeepGBuffer-extended-bright.pdf)) — 2-8x faster than depth peeling for multi-layer visibility. GDC talk "Ray-Traced Irradiance Fields" (Majercik, [GDC Vault](https://www.gdcvault.com)) describes the shipped/production variant used in RTXGI.
- **Two-level radiance caching**: AMD's **GI-1.0** (Boissé, GDC 2023, "Two-Level Radiance Caching for Fast and Scalable Real-Time GI in Games") — world-space large probes + screen-space surface probes, for HWRT games. Academic successor: **"Radiance Caching with On-Surface Caches for Real-Time Global Illumination"** (Tatzgern et al., 2024) — caches directional radiance on primary and secondary hit surfaces, positioned as a fix for Lumen-style screen-space probes (disocclusion, off-screen light). Production note: GPU Zen 4 chapter on **radiance caching in Assassin's Creed Shadows** documents biases in Lumen's screen-probe approach.
- **PRT lineage** (precomputed radiance transfer, Sloan 2002+): largely abandoned for fully dynamic GI because transfer is baked; survives only in specialized static setups. Its intellectual heir is the irradiance-probe field.
- Sparse voxel radiance caching + screen-space probes for **mobile GI** (Computer Graphics Forum, 2025) exists as a recent mobile-targeting paper. **[unverified details]**

**Open gap:** all strong probe methods still assume a ray-tracing pass (HWRT or SDF) to fill probes. Nobody has published a probe-GI that runs well on a GPU *without* any RT or SDF tracer at high quality. Probe visibility (leak prevention) remains the classic unresolved problem — DDGI's moments + relocation is the best-known fix, at the cost of extra rays and memory.

---

## 3. ReSTIR family

- **ReSTIR DI** (Bitterli et al., SIGGRAPH 2020): spatiotemporal resampling (RIS) of direct-light samples in "reservoirs"; millions of lights, ~1 ray/pixel. **ReSTIR GI** (Lin et al. 2022) extends to indirect. **ReSTIR PT** (Lin et al., SIGGRAPH 2022, [paper](https://dl.acm.org/doi/10.1145/3528223.3530158)) — generalized path-traced resampler, "interactive on complex scenes", cost ~1/rays-per-pixel. Survey: ["A Gentle Introduction to ReSTIR" (Wyman et al.)](https://graphics.cs.cmu.edu/projects/restir/); math explainer: [agraphicsguynotes.com](https://agraphicsguynotes.com/posts/understanding_the_math_behind_restir_gi).
- **RTXDI SDK** ([GitHub integration guide](https://github.com/NVIDIA-RTX/RTXDI/blob/main/Doc/Integration.md)) ships DI/GI/PT modules + grid-based light presampling (Boksansky 2021, [NVIDIA blog](https://developer.nvidia.com/blog/rendering-many-lights-grid-based-light-presampling-and-zero-constant-buffer-reservoirs/)) — less noise at lower cost than the paper version. Cost is largely independent of light count; scales with candidate count M and reuse radii. **[unverified]** community claims of "sub-ms DI passes on modern RTX GPUs" — plausible but dependent on scene/light count and denoiser quality.
- **Reality check for low-end:** ReSTIR needs *initial rays*. ReSTIR DI's temporal/spatial reuse is cheap, but ReSTIR GI requires tracing to secondary surfaces first, then requires a denoiser. On non-RT hardware there are no BVH-friendly trace units, so ReSTIR GI has effectively **not moved below RTX-class hardware** — the "moved to lower hardware" story applies mostly to DI (many lights), via screen-space and analytic shading variants. Conditional/weighted RIS extensions ([arXiv 2302.10330](https://arxiv.org/abs/2302.10330)) amortize across frames but still assume initial rays.
- **Why not dominant for GI in games:** integration complexity, denoiser dependency, and the fact that Lumen-style caching gives more stable image quality per ms on console-class budgets. Production GI users (Assassin's Creed, UE 5.5+ HWRT console mode) use ReSTIR ideas for *lights* rather than full GI.

**Open gap:** ReSTIR-GI-on-a-budget for SDF/software tracers (resampling reused across frames over an SDF tracer instead of BVH) appears unexplored publicly.

---

## 4. SDF-based GI outside Lumen

- **Godot 4 SDFGI** (Juan Linietsky, announced 2020; [announcement](https://godotengine.org/article/godot-40-gets-sdf-based-real-time-global-illumination), [docs](https://docs.godotengine.org/en/stable/tutorials/3d/global_illumination/using_sdfgi.html)): semi-real-time diffuse GI tracing against scene SDF cascades that follow the camera; SDF regenerated only on cascade entry/exit. Key tunables documented by Godot itself: probe ray count, **Frames To Converge (30)**, Frames To Update Light (16), **Use Half Resolution** (big savings, aliasing risk), occlusion rays, bounce feedback 0.3-0.5, Y-scale 50-75%. Costs: one of the most GPU-demanding options in Godot; **Forward+ only** (no Mobile/Compatibility renderer); no dynamic occluders/emissives; ~25-frame convergence; cascade shift popping visible on camera movement. There is a community DirectX12 port of Godot's SDFGI onto Microsoft MiniEngine — useful reference implementation for Black Engine. **[unverified]** port link details.
- **SDF-based Dynamic Diffuse GI** (JCGT / independent line): DDGI variant using SDFs for probe relocation and occlusion instead of rays — relevant as an RTX-free probe approach.
- **Mesh-to-SDF generation cost**: UE generates mesh SDFs offline (Doom-style volumetric SDF, Distributed SDF tracing at build time) and streams them; runtime SDF construction for dynamic meshes is the known hard part (works well for convex/watertight, poorly for thin features). No widely-shipped solution for fully dynamic skinned-mesh SDFs at quality.
- **Crause/other SDF tracer papers**: SDF sphere tracing is the standard algorithm; the literature is mature; what remains open is *dynamic* SDF maintenance (streamed updates, streaming atlases — solved partially by UE) and *SDF-Shadow/SDF-AO quality* (anisotropy bias, banding).

**Open gap:** incremental/local SDF updates for *dynamic* objects on low-end hardware (rebuild a small brick of the GDF per frame instead of full regeneration) — Godot sidesteps this (static-only), UE amortizes; a clean solution would differentiate Black Engine.

---

## 5. Low-end / potato-hardware reality

- **GTX 1650 (no RT cores, Turing, 4 GB):** Lumen Software RT does run (SM6 requirement met) but community tests from early UE5 show glitches, stutter, and editor-level (not shipping) performance ([example test](https://www.youtube.com/watch?v=pzVc2Gypv7A)). **[unverified]** no reliable shipping numbers; practical experience says 30-60 FPS at 720-1080p with aggressive settings is achievable for small scenes. Lumen Probes/Lumen Lite in 5.8 are explicitly aimed at this class (community: ~2x faster, **[unverified]**).
- **Half-res + denoise tricks:** the standard industry recipe — trace/compute GI at half resolution, reproject + temporally accumulate (SVGF-style variance-guided filtering, from Schied et al. 2017), then upsample using depth/normal guides. This is what Lumen (half/quarter-res screen probes + temporal accumulation), Godot SDFGI (Use Half Resolution option), and virtually every shipped GI do. **OpenImageDenoise** is offline-quality CPU ML denoising — not used in games in real time; its role is as an offline quality reference. **[unverified]** claims of OIDN running in-game in real time on low-end GPU exist but nothing shippable is published.
- **Intel ASSAO** (Adaptive Screen Space AO, Intel, 2016; open source on GitHub): pure-compute SSAO with adaptive sampling — the canonical "cheap AO that looks good on iGPU" reference. It solves AO only, not GI; the analogous "cheap GI" for iGPUs today is screen-space ray marching (SSGI/SSR variants, e.g., Unreal's SSRT, Unity HDRP's SSGI, Godot SSIL) — all screen-limited, leak-when-off-screen.
- **Switch 2-class hardware:** custom Nvidia **T239** SoC (Samsung 8N), 8x Cortex-A78C, **12 RT cores + 48 Tensor cores**, 12 GB LPDDR5X 128-bit, ~10x Tegra X1 ([TechPowerUp](https://www.techpowerup.com/gpu-specs/switch-2-gpu.c4313)). Nintendo officially confirmed **DLSS + ray tracing**. UE 5.8 docs list **Switch 2 as a supported Lumen HWRT platform** (verified above from the Lumen Technical Details page). That is the clearest signal: the low-end dynamic-GI target of 2026 is "RT-capable mobile-class GPU with tensor cores", i.e., hardware RT + DLSS upscaling + software-ish fallback below that.
- **Integrated GPUs (Iris Xe / Vega / RDNA2 iGPU):** no public shipping dynamic-GI title on these. Best-known practice: screen-space GI at reduced resolution, baked/ambient-probe hybrid, or SSR/SSGI only. Godot SDFGI "needs aggressive tweaks" on iGPU; UE excludes pre-SM6 platforms entirely and recommends Distance Field AO there.

**Open gap:** a *tiered* GI architecture is clearly the unmet product need: (T0) screen-space + baked probes for iGPU; (T1) SDF/probe dynamic GI (Lumen-Probe/Godot-SDFGI class) for GTX 1650 / Switch-class; (T2) HWRT + ReSTIR/NRC for RTX class. No open-source engine ships all three tiers from one GI core.

---

## 6. Novel 2024-2026 directions

- **Neural Radiance Caching (NRC)** (Müller, Novák et al., SIGGRAPH 2021, [NVIDIA page](https://research.nvidia.com/publication/2021-06_real-time-neural-radiance-caching-path-tracing), [project page](https://jannovak.info/publications/NRC/index.html)): tiny MLP trained online on radiance features; replaces multi-bounce path termination; enables ~1 spp real-time path tracing in dynamic scenes. Shipped inside Cyberpunk 2077 Overdrive path tracing + RTX Remix. 2025 work: **NRC on mobile GPU** (Allen et al. 2025) — hybrid renderer with NRC under tight mobile budgets. **[unverified]** perf numbers. The NRC-AMD-Unity collaboration teaser exists but no public shippable integration for games at large.
- **Gaussian splatting for GI**: serious attempts now exist but are research-grade:
  - [Real-time Global Illumination for Dynamic 3D Gaussian Scenes](https://arxiv.org/html/2503.17897v1) (arXiv Mar 2025) — GI pipeline for dynamic Gaussian scenes incl. glossy materials, multiple dynamic lights.
  - [Relightable 3D Gaussians](https://github.com/NJU-3DV/Relightable3DGaussian) (ECCV 2024) — BRDF decomposition + ray tracing for real-time relighting of captured scenes.
  - [GHPT — Real-Time Relightable Gaussian Splatting with Hybrid Path Tracing](https://arxiv.org) (2025) and [Dynamic GI for Interactive Gaussian Scenes](https://arxiv.org) (2025).
  - Practitioner writeup: [Real-Time Lighting with Gaussian Splats — Andrew Chan](https://andrewkchan.dev/posts/lit-splat.html) — deferred-style shading on splats with depth-derived normals; honest about limitations (no real GI, just shading).
  - 4DGS relighting at scale in UE (GaussianCrowds tooling). **[unverified]**
  These apply GI *to splat content*, not splatting *as a GI cache*. No credible "Gaussian probe" (splats as radiance cache inside a rasterizer) has shipped.
- **On-surface radiance caching** (Tatzgern 2024, above) is the most promising "new cache shape" — replaces screen-space probes with caches glued to hit surfaces, fixing disocclusion/off-screen light problems.
- **Analytical/wave GI**: little serious real-time work; the PRT family was the analytical attempt and is effectively closed. Remaining niche: analytic single-bounce approximations used as temporal candidates inside stochastic GI (common trick, rarely published).
- **Neural irradiance fields in engines**: NVIDIA RTXGI + NRC convergence; Unity/AMD neural cache teaser. Nothing independently reproducible for an open engine yet.

---

## 7. OPEN GAPS FOR BLACK-HORIZON (ranked)

1. **Tiered single-core GI.** One GI core that degrades cleanly: screen-space fallback → SDF-traced world probes (DDGI-style octahedral + moments + relocation) → HWRT probe filling. Nothing open-source ships this today; Godot has SDFGI (static-only, Forward+ only), UE has 3 systems (SSGI legacy, Lumen, Lumen Probes) with no shared core. Highest leverage, matches the potato-hardware mandate.
2. **DDGI without dedicated RT hardware.** DDGI's probe pass was demonstrated at ~4 ms on RTX 2080; nobody has published a tuned variant for GTX 1650 / RDNA2-iGPU where probe rays are traced against **SDFs** (cheap, no BVH) at low probe counts with strong temporal reuse. This is Black Engine's most obvious differentiator and is feasible per Godot SDFGI evidence.
3. **Dynamic-SDF maintenance.** Streaming + incremental update of per-object SDFs and the Global SDF for *moving/deforming* objects is unsolved in every engine; Lumen's answer (Nanite + capture) assumes next-gen raster budgets. A cheap "SDF brick rebuild queue" would serve GI + AO + shadows + reflections simultaneously.
4. **Lumen-Probes-class probe final gather with published numbers.** Epic's 2025-2026 pivot proves the direction; public quality/cost data is still thin and content-creator-derived. An open implementation with real benchmarks on GTX 1650 / Steam Deck / Switch 2-class would be a first.
5. **On-surface radiance caches** (Tatzgern 2024) as an alternative to screen-space probes — fixes Lumen's documented disocclusion/off-screen-light biases (corroborated by the Assassin's Creed Shadows GPU Zen 4 chapter). Research-grade only; open-source implementations do not exist.
6. **NRC for raster GI caches.** Neural radiance caching is proven for path tracing at 1 spp and now demonstrated on mobile; nobody has replaced a probe cache's distant-light term with a small online MLP in a rasterizer pipeline. High novelty, high risk (training stability, hardware NPU/Tensor availability on potato hardware).
7. **Splat-based GI content path.** GI for Gaussian-splat worlds exists only in papers; if Black Engine ever wants splat content, relighting splats with the engine's own GI (deferred splat shading with probe irradiance) is nearly untouched territory.

### Honesty notes
- All "2x faster Lumen Lite" and GTX 1650 figures are community/creator measurements, not vendor benchmarks.
- DDGI ~4 ms figure is from memory of the paper's tables; the JCGT page fetch returned empty — re-verify against the PDF before quoting externally.
- The "Tatzgern 2024 on-surface caches" and "AC Shadows radiance caching" items come from search-result summaries; both have primary sources (Wiley CGF 2024; GPU Zen 4) not yet fetched in full.
