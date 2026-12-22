# Black Engine Research 07 — Materials, Textures & Transparency

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

**Research date:** 2026-11-07 · **Researcher:** ZCode fleet (serpkite primary) · **Scope:** texture representation/compression, virtual texturing, material shading models, order-independent transparency. Reference tier GTX 1650-class.
**Evidence rules:** identical to briefs 01–06 — "proven" = linked source reports it with hardware attached; "unverified" = could not check primary; no Black Engine measurements performed.

---

## 1. TEXTURE COMPRESSION: THE BC/ASTC BASELINE

**Proven.**
- BCn formats are fixed-function-decodable block compression: BC1 4bpp, BC7 8bpp high-quality RGBA. ASTC (ARM+AMD) scales 2–8 bpp with better quality per bit (ARM: at 2bpp ASTC beats PVRTC by >2dB; at 3.56bpp it beats DXT1@4bpp) — [ARM ASTC announcement](https://developer.arm.com/community), [basis_universal wiki](https://github.com/BinomialLLC/basis_universal/wiki/JPEG-for-ASTC). On desktop D3D12, **BC1/BC7 are the practical floor and ceiling** — universally hardware-supported.
- A detailed scene "can easily need 6.5GB VRAM for textures" uncompressed-era claims circulate; BC-compressed with streaming is how AAA fits — community-reported magnitude, **unverified** as a general figure.
- NVIDIA NTC (neural texture compression, brief 04 §2.2): ~16× texels at comparable footprint — paper-level claim, page access-denied this session, **unverified**.

**Open gap (BM/BH-adjacent):** BC7 at 8bpp is the memory floor we inherit. A Black-native codec would have to beat *fixed-function hardware sampling* of BC formats — that's the bar, and it's brutal. The realistic Black play is not replacing BC but **avoiding loading what isn't needed** (virtualization, below) — same philosophy as BM for geometry.

---

## 2. VIRTUAL TEXTURING: LINEAGE + A 2025 TWIST

**Proven.**
- Software VT lineage: id MegaTexture (Barrett's feedback-buffer design, 2008) — render a low-res "page table" pass, read back which tiles were sampled, stream those in. UE ships **Streaming Virtual Textures** (4.23+) and **Runtime Virtual Textures** (GPU-generated, for landscape blending): page-table texture where each pixel = 1 tile of the physical cache ([Epic RVT docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/runtime-virtual-texturing-in-unreal-engine)).
- **The 2025 verdict — FULLY VERIFIED (paper in repo: `research/pdfs/hardware-vt-sad-state-2025.pdf`, Richermoz & Neyret, HAL hal-05138369, CC-BY):**
  - **Scale legend:** Rage used a single 128k×128k virtual texture (64GB-equivalent at 4B/texel) on a PS3 with **256MB VRAM**.
  - **Tile binding is the killer:** up to **100ms to bind 1000 tiles** on bad drivers; **~300× disparity** between fastest and slowest driver; **NVIDIA Windows + AMD Windows drivers "not performant enough to be commercially usable"** (the two drivers that matter for PC gaming!). Only NVK/Intel-Linux approach real-time. Software binding (a single GPU-memory table write) is *consistent across drivers and beats every hardware binding result* — "software virtual textures are still the preferred choice for most developers today."
  - **Sampling:** hardware sparse ≈ regular texture speed; software sparse ≈ **50% of hardware** — the sampling cost of software VT is real but acceptable.
  - **Other hardware limits:** max sizes 32k²/16k³ (NVIDIA), 16k²/8k³ (AMD), 16k²/2k³ (Intel); tile-status queries only return a boolean "all-touched-tiles-bound" bitfield (no per-tile info, no lowest-bound-mip); **anisotropic filtering: NVIDIA 16×, Intel 4×, AMD none**; tile binding is **CPU-API-only** (no GPU-side rebinding — a GPU-driven pipeline has to synchronize); fixed **64KB standardized tiles**.
  - **The border-overhead trap (our tier's math):** with 128×128 tiles, 16× aniso + mipmap borders = **95% memory overhead**. This is why UE uses stochastic mip interpolation and caps aniso at 4× by default. The overhead formula is in the paper (eq. for o = (1+s·a/t)^d·(1+m/2^d)−1).
  - Their proposal (and GigaVoxels DP 2024's): a new VT API with **user-managed tile maps** — the API direction our G-MAT-1 assumes.

**Open gap:** nobody ships a virtual-texture system where **the page manager is shared with the geometry streaming system**. Nanite pages clusters; VT pages texture tiles; both need the same residency/priority/deadline machinery. BM's streaming scheduler (Gap Map G1) should own texture pages too — one residency brain for geometry + textures = unshipped, and it's exactly the potato-first lever. **This is the materials-side headline for Black Engine.**

---

## 3. MATERIAL MODELS: FROM DISNEY TO SUBSTRATE

**Proven.**
- **Disney BRDF (Burley 2012)** → became the industry's parameter vocabulary (baseColor, metallic, roughness, specular, sheen, clearcoat). UE's mobile PBR path literally documents reusing "the Specular parameter as defined in Disney's model" ([Epic mobile PBR](https://dev.epicgames.com/documentation/en-us/unreal-engine/physically-based-shading-on-mobile)).
- **UE Substrate** (5.x): generalizes to a layered **BSDF "slab" graph** — physically combining metal/clearcoat/skin/fabric behaviors instead of fixed shading models ([community/okara3d breakdown](https://note.com/okara3d/n/n4b2c3511e800); Epic docs). Cost: heavier shader permutations, visible community friction during migration (feedback threads 2022–2024).
- Fixed-model PBR (single-layer) remains the default UE path for perf — Substrate is opt-in.

**Engineering read for BE:** Substrate's layered generality is powerful but permutation-explosive — the exact opposite of our "afternoon learning curve + few shader permutations" pillar. Black materials: one PBR core (Disney-vocabulary), **composition via explicit layer stack with bounded depth** (e.g. ≤2 layers: base + coat/SSS), compiled to few permutations. Stylized/toon (Lightning's LCD face!) as a first-class mode, not a hacks-branch. **No gap to claim novelty here — this is a scope decision, not an invention.**

---

## 4. ORDER-INDEPENDENT TRANSPARENCY (OIT)

**Proven.**
- **WBOIT** (McGuire & Bavoil 2013): single pass, 2 MRTs, fixed-point-bounded cost, order-independent — quality degrades with heterogeneous alpha/thin structures ([journal page](https://jcgt.org/published/0002/02/09/), [jmpp summary](https://therealmjp.github.io/posts/weighted-blended-oit/)). Cesium ships it for globes.
- **MBOIT / moment-based OIT** (Peters et al. 2017, MOM-BD 2018): fits a moment series to the transmittance function — better quality than WBOIT, bounded memory (few moment buffers). Adopted by three.js as its OIT answer (2025) — community-verified adoption, **unverified** specifics.
- **ML-OIT** (Tsopouridis et al. 2024, Wiley): machine-learned approximate OIT in real time with shader source — research-grade, cited by 8; needs the "tiny-ML on 1650" reality check from brief 04 before believing.
- Per-pixel linked lists (full correctness): unbounded memory → dead for our tier.

**Open gap:** every OIT method is a separate pass with its own buffers. **Nobody integrates OIT with the visibility-buffer/software-raster pipeline** (transparency can't go through the opaque vis-buffer — but the *moment accumulation* could ride the same compute dispatch as BM's rasterization). A BM-native OIT = one dispatch, shared buffers with BM = plausible novelty, testable. **Also:** brief 02 noted splats-as-GI-cache doesn't exist; splats and OIT share the alpha-compositing problem — one Black alpha system could serve both.

---

## RANKED OPENINGS FOR BLACK ENGINE (materials/transparency)

| Rank | Opening | Test | Stop |
|---|---|---|---|
| 1 | **Unified residency brain: one streaming scheduler owning geometry clusters AND texture pages** (extends G1; hardware-VT's tile-management weakness is the opening) | Stream a scene with both cluster and tile pressure; compare against separate UE-style systems on p95/p99 + missed-page stalls | If no measurable win vs two independent systems |
| 2 | **BM-native OIT riding the vis-buffer dispatch** (moment-based, shared buffers) | Render heavy-transparency scene vs standalone WBOIT/MBOIT pass; full-frame cost | If separate-pass OIT wins |
| 3 | **Bounded-depth layer stack materials** (≤2 layers, few permutations) — scope decision enabling the "afternoon" pillar | Count permutations; shader compile time; artist expressiveness check on Lightning's materials | If artists hit the depth limit constantly |
| 4 | Black-native texture codec (beyond BC7) | Beat BC7 quality/bandwidth on representative textures | Almost certainly dead — fixed-function sampling is the bar; attempt only after 1–3 ship |

## DEAD ENDS TO AVOID
- ❌ Believing sparse/hardware VT is "free virtual texturing" — tile management is the killer (2025 evidence).
- ❌ Per-pixel linked lists on 4GB cards — unbounded memory.
- ❌ Replacing BC7 hardware sampling with a custom codec "because ours could be better" — the fixed-function bar is near-unbeatable; virtualize instead.
- ❌ Substrate-style full BSDF graphs — permutation explosion vs our pillar; bounded layers instead.
- ❌ ML-OIT on 1650 without the tiny-ML budget check (brief 04 §2.4 math).
- ❌ Presenting "16× texels" NTC as a VRAM spec — paper-level, quality-conditional.

## Native interchange lessons and reusable qualification (2026-12-22)

Research-to-practice update: supported native material partitions, common UV transforms, UV1, bounded shared PNG/JPEG, sRGB versus linear maps, mirrored tangent signs, normal-map conversion and actual PBR/shadow comparisons. Additional map transforms, HDR/advanced extensions, texture containers and full blending remain separate gates.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)
