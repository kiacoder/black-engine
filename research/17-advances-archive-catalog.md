# Black Engine Research 17 — Advances in Real-Time Rendering Archive Catalog & Crawl Ledger

**Evidence scope.** The [November 21 checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md) and [lighting study](21-black-horizon-v1-lighting-foundations.md) record earlier work. For supported features and open tasks, use [current status](../docs/CURRENT_STATUS.md) and [next work](../docs/NEXT.md).

**Research date:** 2026-11-08 · **Archive:** https://advances.realtimerendering.com/ · **Purpose:** map the archive as a long-term primary-source index for Black Engine research; do not treat indexing as full content extraction.

## 0. Honest status — what this work did and did not do

This is **an archive inventory plus a priority map**, not a full scrape/read of every paper or talk.

- Direct browser inspection confirmed a chronological homepage with annual course pages from **SIGGRAPH 2006 through 2026** and a link to the official Advances YouTube channel.
- Per-year metadata JSON files were saved under `research/advances-index-sYYYY.json`; additional browser-generated catalogs: `advances-master-index.json`, `advances-all-years-extracted.json`, and `advances-complete-catalog.json`.
- An extraction pass counted **21 year records, 480 links, 121 `.pdf` links, 92 `.pptx` links** in the records it had. These counts are **not an exhaustive census**: some years (especially 2022/2023 in the fetch path) returned empty/incomplete records; older HTML pages use different markup; some links repeat, include non-talk resources, or point to external items. In `advances-complete-catalog.json`, `talks=0` often means extraction failed to recognize old heading formats, **not that the year had no talks**. Treat totals as lower-bound snapshot data only.
- **Commit integrity (verified):** commit `ae383bf` contains the 21 annual JSON snapshots plus the combined catalogs and the original 57-line Markdown catalog. Commit `39cfc91` records the later detailed rewrite of this Markdown file only. Thus the raw JSON is already tracked; the current Markdown correction still needs its own commit.
- The per-year JSON files reliably capture many direct document URLs, titles/abstracts where page layout allowed. They **do not contain full paper contents**; talk-title extraction was incomplete in the older years. Some years' direct page was visible in browser but a same-origin fetch from the page failed or returned partial text. In particular, 2022/2023 files need repair.
- No bulk-download was done. Files can be enormous (the 2026 listing includes 436–469MB PPTX files; small PDFs with speaker notes are often available instead). No access controls were bypassed.
- **Copyright:** archive access is not permission to republish its PDFs/PPTX. Keep source URLs and attribution. Download only the particular primary files needed for research; preserve them locally for internal analysis, not redistribution, unless the file states a license.

## 1. Site structure and access facts

- Archive homepage: `https://advances.realtimerendering.com/`
- Standard year index: `https://advances.realtimerendering.com/sYYYY/index.html`; some older pages use `.htm`. Legacy pages may have wrong/missing page titles/year metadata (e.g. `/s2008/index.html` returned a title saying SIGGRAPH 2007), so trust page content/date, not URL/title alone.
- Homepage describes a SIGGRAPH course first presented in 2006, a “living time capsule” spanning two decades, and provides the official YouTube channel: `https://www.youtube.com/channel/UC9V4KS8ggGQe_Hfeg1OQrWw`.
- Direct archive pages are readable via interactive browser, while some search/crawl endpoints fail, time out, or return security errors. A year-by-year browser traversal is currently the dependable index route.
- Main pages include: course description, syllabus, speaker, talk title, abstract, speaker bio, material links, and sometimes slide PDFs with notes. Older pages may have resource links without clean talk anchors; a parser must walk DOM sections and associate the nearest preceding talk title rather than assume `a[href^="#"]` is complete.

## 2. Raw crawl files and known parser caveats

- `advances-index-s2006.json` … `advances-index-s2026.json`: individual snapshots, mostly page URL/title/course description/talk-title candidates/document links. These were produced with varying extraction approaches; talk fields are **not normalized or complete**.
- `advances-master-index.json`, `advances-all-years-extracted.json`, `advances-complete-catalog.json`: whole-archive browser fetch attempts. Keep these as raw evidence; do not present their title counts as authoritative.
- Known problems: 2022/2023 had empty results on one bulk same-origin `fetch` pass but direct browser navigation worked; `/s2008/` title/date mismatch; 2006–2012 talk names often appear as headings or plain text rather than anchor links; some old file types are `.ppt`, `.avi`, `.zip`, `.dds` and won't be counted by the PDF/PPTX-only metrics.
- Correct next catalog pass: revisit 2006–2023 individually with normal page navigation, parse DOM sections around `Abstract`, `Speaker Bio`, `Materials`; normalize talk records as `{year,title,speakers,abstract,materialLinks,sourcePage,accessStatus}`; count unique talks only after dedup by normalized `(year,title)`; record unavailable rather than empty.

## 3. Verified high-priority material — title, abstract claim, source

### 2026 — current frontier

1. **ORCA: Online Radiance Cache Acceleration** (EA SEED, Jon Greenberg). Abstract: path-tracing acceleration via an instantaneous cache that does **not depend on temporal history**; data structures don't need to persist frame-to-frame; intended for fully dynamic scenes. Potential BH/NRC alternative; needs actual notes/PDF analysis before any benchmark claims. Index: [2026 ORCA](https://advances.realtimerendering.com/s2026/index.html#orca_ea_seed). PPTX listed at 436MB (too large for casual retrieval).
2. **Upgrading PSSR on PlayStation 5 Pro** (Sony, Daniel Craig). Abstract: launch PSSR placed nearly the whole reconstruction path in one color-predicting network; upgraded PSSR restored explicit closed-form solutions for tasks with known efficient algorithms and narrowed ML to pattern recognition. Abstract claims improved quality/temporal stability and reduced runtime/memory/training cost by reducing the model’s job. **BU lesson:** do not make neural inference solve problems with known math. [PDF+notes 5.3MB](https://advances.realtimerendering.com/s2026/content/siggraph2026_advances_dcraig_v1_0_publish.pdf).
3. **Variable Rate Ray Tracing (Call of Duty: Modern Warfare 4)** (Activision Infinity Ward, Michał Olejnik). Abstract: temporal-gradient prepass + explicit disocclusion detector; adapt per-pixel ray count (<1 spp stable, >1 spp unstable); GPU scheduler reallocates rays while preserving a constant frame ray budget, aiming for stable cost under fast camera/dynamic events. Relevant to G-LIGHT-2, G3 and BU temporal stability. [PDF+notes 12.3MB](https://advances.realtimerendering.com/s2026/content/SIGGRAPH2026%20-%20Micha%C5%82%20Olejnik%20-%20Variable%20Rate%20Ray%20Tracing%20in%20COD%20MW4.pdf).
4. **SLIM: Scaling User-Generated 3D Worlds on Roblox**. Abstract: cloud-generated device-adaptive runtime representations, at petabyte content scale, preserving appearance/behavior/semantics and falling back to original content when semantics are needed. Useful for representation selection/G1, but cloud-based and therefore not directly our local-only target. [PDF+notes 20MB](https://advances.realtimerendering.com/s2026/content/SMAK_SIG26_SLIM-Scaling_User-Generated_3D_Worlds_on_Roblox_8_Aug_2026.pdf).
5. **Adaptive Tessellation and Subdivision** (Meta, John Hable). Abstract: compute-based clamped parallelogram tessellation, seam welding, screen-adaptive mesh pipeline, Catmull–Clark subdivision with semi-sharp creases. Relevant BM displacement/G5. [PDF+notes 8.5MB](https://advances.realtimerendering.com/s2026/content/Adaptive%20Tessellation%20and%20Subdivision_7.pdf).
6. **Smolder: Real-Time Volumetric Effect Rendering in Glacier / 007 First Light**. Abstract: integrated scalable volumetric effect framework working with opaque, transparent and fog layers plus all lighting systems; artists use effects like ordinary VFX, including player-controlled gadgets. Relevant BX, but large notes PDF (30MB). [PDF+notes](https://advances.realtimerendering.com/s2026/content/AlexanderMueller_Smolder_Siggraph26.pdf).

### 2025 — stochastic lighting, RTGI, transparency, low-end

1. **MegaLights: Stochastic Direct Lighting in UE5**. Complete direct-light path: light sampling, ray guidance, RT pipeline, geometry mismatch handling, scalability, translucency, volumetrics, sample shading and denoising. Relevant G-LIGHT-2; compare its abstract to the full paper already in `research/08`. [PDF 14MB](https://advances.realtimerendering.com/s2025/content/MegaLights_Stochastic_Direct_Lighting_2025.pdf).
2. **Fast as Hell: idTech8 GI**. id Software transitioned DOOM: The Dark Ages from baked to real-time GI while targeting 60Hz+ across platforms. This is a critical BH low/console-tier comparator, not yet fully analyzed. [PDF 3MB](https://advances.realtimerendering.com/s2025/content/SOUSA_SIGGRAPH_2025_Final.pdf).
3. **Stochastic Tile-Based Lighting in HypeHype**. Two-stage sampling: big screen tiles select a subset of lights via stratified reservoir sampling and coarse PDF; smaller tiles resample from those reservoirs via refined PDF. Abstract explicitly targets entry-level mobile; high-value G-LIGHT-2 comparison. [PDF+notes 3MB](https://advances.realtimerendering.com/s2025/content/s2025_stb_lighting_v1.1_notes.pdf).
4. **Ray Tracing the World of Assassin’s Creed Shadows**. Large-scale dynamic open-world RTGI; challenges include translucent geometry, thin walls, small windows, dense vegetation, RT specular, tight schedule. Important BH failure-case test matrix. [PDF 14MB](https://advances.realtimerendering.com/s2025/content/Advances%202025%20-%20Raytracing%20the%20world%20of%20Assassin's%20Creed%20Shadows.pdf).
5. **Adaptive Voxel-Based OIT (AVBOIT)** (Call of Duty). New OIT algorithm; abstract promises implementation/performance tradeoffs across platforms and comparison to industry algorithms. Direct G-MAT-2 continuation; obtain PDF and compare with WBOIT/MBOIT. [PDF 6MB](https://advances.realtimerendering.com/s2025/content/AVBOIT_SIG2025_MDROBOT-final.pdf).
6. **Hybrid ReSTIR Path Tracing + Diffusion SSS** (NVIDIA). Single scattering via brute-force volumetric path tracing, multiple scattering via physically based diffusion; ReSTIR spatial/temporal reuse. Relevant translucency/VFX; abstract only reviewed. [PDF 6.3MB](https://advances.realtimerendering.com/s2025/content/sss-siggraph-2025-advances-published.pdf).
7. **Strand Hair/Fur in Indiana Jones and the Great Circle**. Strand hair is the only human-hair representation in a 60Hz game across broad hardware, with GPU raster/shading optimizations. Relevant character pipeline, but not same as Lightning’s quills. [PDF](https://advances.realtimerendering.com/s2025/content/Strand%20Hair%20in%20IJGC%20-%20Final%20Slides%20(Post-Conference).pdf).

### 2024 — GPU pipelines, mobile LOD, production GI

1. **NanoMesh / Adaptive LOD pipeline on mobile** (Tencent, Shun Cao). Relevant to mobile cluster rendering/LOD, G2/G5. [PDF 2.6MB](https://advances.realtimerendering.com/s2024/content/Cao-NanoMesh/AdavanceRealtimeRendering_NanoMesh0810.pdf).
2. **Variable Rate Shading with Visibility Buffer Rendering** (John Hable). Direct vis-buffer/VRS cross-over; relevant BM+BU. [PPTX 35MB](https://advances.realtimerendering.com/s2024/content/Hable/Advances_SIGGRAPH_2024_VisibilityVRS-SIGGRAPH_Advances_2024.pptx).
3. **Shipping Dynamic GI in Frostbite (GIBS2)**. Production dynamic GI update; compare to BH/DDGI/Lumen. [PDF 7MB](https://advances.realtimerendering.com/s2024/content/EA-GIBS2/Apers_Advances-s2024_Shipping-Dynamic-GI.pdf).
4. **Neural Light Grid** (Activision). ML-based irradiance-volume modernization; compare against DDGI and the PSSR lesson about narrowing ML’s responsibilities. [PDF+notes 6MB](https://advances.realtimerendering.com/s2024/content/Iwanicki/Advances_SIGGRAPH_2024_Neural_LightGrid.pdf).
5. **Scalable large-scale components with CBTs** (Intel). Possible component/cluster data structure for BM; talk acronym/technical details need retrieval. [PDF 12.5MB](https://advances.realtimerendering.com/s2024/content/Intel/large_scale_cbt_slides_siggraph_advances_2024.pdf).
6. **Serac shader authoring in Frostbite**. Shader-language/material-authoring architecture; relevance to small API, compile permutations and tooling. [PPTX 78.3MB](https://advances.realtimerendering.com/s2024/content/EA-Serac/Flexible%20and%20Extensible%20Shader%20Authoring%20in%20Frostbite%20with%20Serac-SIGGRAPH2024Advances_8.2.2024.pptx).
7. **Call of Duty Caldera USD dataset**. Potential benchmark scene; inspect dataset license, size and suitability before adoption. [Activision GitHub](https://github.com/Activision/caldera).

## 4. Next extraction sequence (do not bulk download)

1. **Download small PDF-with-notes first:** PSSR 2026; VRRT 2026; NanoMesh 2024; GIBS2 2024; Neural Light Grid 2024; HypeHype lighting 2025; idTech8 GI 2025; AVBOIT 2025; Assassin’s Creed Shadows RT 2025.
2. Parse speaker notes/PDF text, store technical results with exact page, test hardware, resolution, settings, cost scope, and caveats.
3. Before larger downloads ask Director only if a file is blocked/too large or needs human access.
4. Later, inspect early years (2006–2012) carefully: older indexes often provide course notes as combined PDFs, plus AVI/PPT resources; title extraction is less regular. Extract only foundational topics not already covered by modern research.
5. Update Gap Map only for findings that materially alter an opening or its feasibility; don't turn archive coverage into a feature wish-list.
