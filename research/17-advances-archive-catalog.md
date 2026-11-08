# Black Engine Research 17 — Advances in Real-Time Rendering Archive Catalog

**Research date:** 2026-11-08 · **Source:** [Advances in Real-Time Rendering in Games](https://advances.realtimerendering.com/) and its yearly course indexes. **Purpose:** create a source-of-truth index so Black Engine research can search two decades of practitioner talks without downloading every slide deck.

## Scope and scrape method

- Archive describes itself as a SIGGRAPH course first presented in **2006**; yearly index URLs follow `https://advances.realtimerendering.com/sYYYY/index.html` (some older years use `.htm`). The home page links yearly editions through **2026** and the official YouTube channel.
- Browser-side indexing retrieved the annual pages for 2006–2026 and stored raw metadata/link catalogs in `research/advances-all-years-extracted.json` and `research/advances-index-sYYYY.json`.
- Current catalog has **21 yearly page records**, **480 extracted links**, including **121 PDF** and **92 PPTX** links from the successful pages. These are link counts, not distinct paper/talk counts (some documents are repeated, one talk may have several files, some indexes contain ancillary content).
- Important coverage caveat: some archive pages (notably 2022/2023 during a second fetch pass) returned incomplete/empty data through the browser fetch even though their pages were readable by direct navigation earlier. Older pages also have different HTML and don't consistently mark talk names as anchor headings. Therefore the 480-link figure is a **partial captured inventory**, not a guaranteed exhaustive census. Never infer a year has zero content from missing records. First-pass per-year records are also saved separately.
- No bulk downloads were performed by this catalog pass. Full-size slide decks can be enormous: the 2026 index lists e.g. 436MB and 469MB PPTX files as well as smaller PDFs with notes. Metadata-first avoids unnecessary storage and bandwidth.
- Content is copyrighted unless a specific file states a reuse license. Cataloging links and research notes is not permission to redistribute decks.

## Archive map

- Home: https://advances.realtimerendering.com/
- Yearly indexes: `/s2006/index.html` through `/s2026/index.html` (verify exact `.html`/`.htm` per year)
- Official YouTube channel linked by the home page: https://www.youtube.com/channel/UC9V4KS8ggGQe_Hfeg1OQrWw
- Related companion course: [Open Problems in Real-Time Rendering](https://openproblems.realtimerendering.com/) — promising follow-up archive for unresolved research questions.

## Highest-priority talks for Black Engine (metadata/abstract pass)

### 2026 — directly relevant new work
1. **Speeding up Path Tracing via ORCA (Online Radiance Cache Acceleration)** — EA SEED, Jon Greenberg. Abstract says cache is **frame-local / no temporal-history dependency**, intended for fully dynamic scenes; designed to drop into an existing real-time path tracer with minimal changes. Relevant to BH radiance caching; find/obtain PDF before interpreting implementation details. [Index](https://advances.realtimerendering.com/s2026/index.html#orca_ea_seed)
2. **Upgrading PSSR on PlayStation 5 Pro** — Sony, Daniel Craig. Abstract says launch PSSR made one Color-Predicting Network solve many different tasks; upgraded PSSR restores closed-form solutions where possible and narrows the ML model to pattern recognition, improving quality/stability while reducing runtime, memory, and training cost. **Strong BU lesson: hybrid explicit math + ML may beat a monolithic neural upscaler.** [PDF with notes, 5.3MB](https://advances.realtimerendering.com/s2026/content/siggraph2026_advances_dcraig_v1_0_publish.pdf)
3. **Variable Rate Ray Tracing in Call of Duty: Modern Warfare 4** — Activision Infinity Ward. Abstract describes temporal-gradient prepass + explicit disocclusion detection; allocate <1 spp in stable pixels and >1 spp in unstable pixels; GPU scheduler redistributes rays while preserving a fixed total ray budget per frame. **Directly relevant to G-LIGHT-2 and G3 quality-per-budget scheduling.** [PDF with notes, 12.3MB](https://advances.realtimerendering.com/s2026/content/SIGGRAPH2026%20-%20Micha%C5%82%20Olejnik%20-%20Variable%20Rate%20Ray%20Tracing%20in%20COD%20MW4.pdf)
4. **SLIM: Scaling User-Generated 3D Worlds on Roblox** — Roblox. Cloud-generated device-adaptive runtime representations across millions of devices and petabytes of UGC, with semantic fallback. Relevant to G1 and the low-end/device-adaptive pillar, although cloud-side generation differs from Black Engine's local-only goal. [PDF with notes, 20MB](https://advances.realtimerendering.com/s2026/content/SMAK_SIG26_SLIM-Scaling_User-Generated_3D_Worlds_on_Roblox_8_Aug_2026.pdf)
5. **Adaptive Tessellation and Subdivision** — Meta, John Hable. Compute-based screen-adaptive tessellation, seam welding, clamped parallelogram pattern, Catmull–Clark semi-sharp creases. Relevant to BM displacement / tessellation. [PDF with notes, 8.5MB](https://advances.realtimerendering.com/s2026/content/Adaptive%20Tessellation%20and%20Subdivision_7.pdf)
6. **Smolder — Real-Time Volumetric Effect Rendering in Glacier / 007 First Light** — IO Interactive. Framework integrates volumetric effects with lighting and opaque/transparent/fog layers; relevant to BX but needs materials. [PDF with notes, 30MB](https://advances.realtimerendering.com/s2026/content/AlexanderMueller_Smolder_Siggraph26.pdf)

### 2025 — many-lights / GI / world-scale RT
1. **MegaLights: Stochastic Direct Lighting in Unreal Engine 5** — Epic; direct source for importance sampling, ray guidance, geometry mismatches, scalability, translucency, volumetrics, sample shading and denoising. [PDF](https://advances.realtimerendering.com/s2025/content/MegaLights_Stochastic_Direct_Lighting_2025.pdf)
2. **Fast as Hell: idTech8 Global Illumination** — id Software; how DOOM: The Dark Ages moved from pre-baked GI to real-time to achieve 60Hz+ across platforms. Key low-end comparator for BH. [PDF, 3MB](https://advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf)
3. **Stochastic Tile-Based Lighting in HypeHype** — stochastic two-stage sampling of lights (large tiles then small tiles), targeted down to entry-level mobile GPUs; directly relevant to G-LIGHT-2 and potato-first many-lights. [PDF with notes, 3MB](https://advances.realtimerendering.com/s2025/content/s2025_stb_lighting_v1.1_notes.pdf)
4. **Ray Tracing the World of Assassin's Creed Shadows** — dynamic open-world RTGI; explicitly addresses thin walls, vegetation, translucency, small windows, specular reflection under short development time. Relevant failure cases for BH. [PDF, 14MB](https://advances.realtimerendering.com/s2025/content/Advances%202025%20-%20Raytracing%20the%20world%20of%20Assassin's%20Creed%20Shadows.pdf)
5. **Adaptive Voxel-Based Order-Independent Transparency** — Call of Duty; new OIT algorithm with hardware/performance profile. Direct follow-up to G-MAT-2 and Narkowicz's use of WBOIT for short GI rays. [PDF, 6MB](https://advances.realtimerendering.com/s2025/content/AVBOIT_SIG2025_MDROBOT-final.pdf)
6. **Real-Time Subsurface Scattering via Hybrid ReSTIR-Path-Tracing and Diffusion** — NVIDIA; hybrid single-scatter path tracing + diffusion multiple-scattering, ReSTIR reuse. [PDF, 6.3MB](https://advances.realtimerendering.com/s2025/content/sss-siggraph-2025-advances-published.pdf)
7. **Strand-Based Hair and Fur Rendering in Indiana Jones** — MachineGames; strand hair as only human-hair solution at 60Hz, broad hardware range. Relevant to character pipeline. [PDF](https://advances.realtimerendering.com/s2025/content/Strand%20Hair%20in%20IJGC%20-%20Final%20Slides%20(Post-Conference).pdf)

### 2024 — architecture for BM/BH/BR foundations
1. **Seamless Rendering on Mobile: The Magic of Adaptive LOD Pipeline** — Tencent; mobile-friendly cluster rendering, directly relevant to G2/G5 and lower-end tradeoffs. [PDF, 2.6MB](https://advances.realtimerendering.com/s2024/content/Cao-NanoMesh/AdavanceRealtimeRendering_NanoMesh0810.pdf)
2. **Variable Rate Shading with Visibility Buffer Rendering** — John Hable; direct link between vis-buffer shading and rate control. Relevant to BM + BU. [PPTX, 35MB](https://advances.realtimerendering.com/s2024/content/Hable/Advances_SIGGRAPH_2024_VisibilityVRS-SIGGRAPH_Advances_2024.pptx)
3. **Shipping Dynamic Global Illumination in Frostbite** — EA Frostbite; production GI, successor to the 2021 GIBS talk. [PDF, 7MB](https://advances.realtimerendering.com/s2024/content/EA-GIBS2/Apers_Advances-s2024_Shipping-Dynamic-GI.pdf)
4. **Neural Light Grid: Modernizing Irradiance Volumes with Machine Learning** — Activision; compare against DDGI/Neural Light Grid for BH. [PDF with notes, 6MB](https://advances.realtimerendering.com/s2024/content/Iwanicki/Advances_SIGGRAPH_2024_Neural_LightGrid.pdf)
5. **Achieving Scalable Performances for Large Scale Components with CBTs** — Intel; scalable GPU component/cluster structures, likely relevant to BM but acronym/details need full deck. [PDF, 12.5MB](https://advances.realtimerendering.com/s2024/content/Intel/large_scale_cbt_slides_siggraph_advances_2024.pdf)
6. **Flexible and Extensible Shader Authoring in Frostbite with Serac** — shader/material authoring and compile strategy; relevant to API simplicity/permutation budget. [PPTX, 78.3MB](https://advances.realtimerendering.com/s2024/content/EA-Serac/Flexible%20and%20Extensible%20Shader%20Authoring%20in%20Frostbite%20with%20Serac-SIGGRAPH2024Advances_8.2.2024.pptx)
7. **Call of Duty Open-Source USD Caldera Dataset** — useful open scene/assets for benchmarks, with license/size conditions to inspect. [Dataset](https://github.com/Activision/caldera)

## Selection rule for full-content extraction

Do **not** download everything. Download/read PDFs with speaker notes first; avoid PPTX where a notes PDF exists. Prioritize 2026 PSSR/VRRT/ORCA, 2025 idTech8/MegaLights/HypeHype/AC Shadows/AVBOIT, 2024 NanoMesh/Visibility+VRS/GIBS2/Neural Light Grid/CBTs. Only after reviewing these sources decide whether older course years add enough to justify full archive extraction. Preserve citation, exact source URL, hardware, timing scope, caveats and license for each extracted result.

## Known limitations of current inventory

- The current per-year metadata/link records are raw crawl products; some old years have inconsistent page titles and HTML, and some 2022/2023 responses were incomplete on one pass. Do not claim the initial number of talk anchors is exhaustive.
- No paper/slides were downloaded as part of this archive-map pass. PDFs above are priority links only. Some talks provide PPTX but no PDF notes; those may need Director's help downloading or converting if browser fetching fails.
- YouTube channel is linked by the main archive; transcripts/videos should be indexed separately and matched by talk title/year where available.
