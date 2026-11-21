# Black Engine Research 03 — System-Level Memory & Native Upscaler Support (SOTA)

**2026-11-21 project-status cross-reference:** This is a dated research/engineering record; its original findings, historic targets and benchmark observations are preserved as written. For the current Black-Mesh/Horizon One implementation state (native D3D12/Vulkan H0.1C.2 complete; H0.1C.3 next), see [engine checkpoint](../docs/REPOSITORY_CHECKPOINT_2026-11-21.md). For the updated lighting research synthesis and explicit v1 scope boundary, see [research 21](21-black-horizon-v1-lighting-foundations.md). Do not confuse a research proposal with implemented functionality.

*Research date: 2026-11-07. Scope: (A) CPU RAM ↔ GPU VRAM unification/optimization on Windows; (B) native upscaler support in a custom D3D12 engine with a zero-third-party-code rule. Research only — no implementation recommendations beyond strategy ranking.*

---

## AREA A — SYSTEM-LEVEL MEMORY

### A1. Resizable BAR / Smart Access Memory (ReBAR/SAM)

**What it is.** A PCI-SIG capability that lets the CPU map the GPU's *entire* VRAM over the BAR aperture instead of the legacy 256 MB window. NVIDIA calls it Resizable BAR (RTX 30+); AMD calls it Smart Access Memory (RX 6000+ with Ryzen 3000+). Both require UEFI/CSM-off, Above-4G Decoding, and vendor BIOS support.

**What it enables:**
- CPU direct access to full VRAM — removes the 256 MB windowed-aperture shuffle for CPU→GPU uploads and CPU reads of VRAM.
- GPU sampling of *host* memory through the aperture (textures/buffers can be allocated so the GPU reads them over PCIe directly).
- Drivers can use it for texture pool management: instead of copying an asset into a fixed 256 MB window, the driver maps it directly.

**Measured gains (independent testing):**
- Hardware Unboxed/TechSpot (Apr 2021, 12+ NVIDIA titles): average ~11% at 1080p, ~9% at 1440p, shrinking toward 0% at 4K; best cases ~12–20%, some titles *lose* up to ~10%.
- AMD marketing claimed 11–16% in select AAA titles on RX 6800/6900 + Ryzen 5000 — cherry-picked best cases.
- NVIDIA whitelists specific games in their driver; AMD enables globally. NVIDIA gains are smaller on average.
- Realistic expectation on modern cards: **0–5% average**, with occasional outliers in both directions. Biggest observed benefit is often frame-time consistency (better 1% lows) rather than average FPS.
- Highly motherboard-BIOS dependent: some boards with ReBAR on measure *slower* than off.

**Limitations for Black Engine:**
- It is a platform capability, not an API — the engine cannot "use" it directly; the driver decides. No code change needed to benefit, but no control either.
- Bandwidth over PCIe (see A5) is still ~10–40× lower than VRAM, so ReBAR only helps where CPU/GPU touch the *same* data infrequently (asset upload, driver texture migration, CPU readback).
- Degrades on titles that don't exceed the 256 MB aperture pattern (legacy behavior still fine for small per-frame uploads).

**Sources:** [TechSpot ReBAR testing (via search synthesis)](https://www.techspot.com/review/2234-resizable-bar/), [AMD SAM overview](https://www.amd.com/en/technologies/smart-access-memory), [NVIDIA ReBAR blog](https://www.nvidia.com/en-us/geforce/news/geforce-rtx-3060-resizable-bar/).

### A2. DirectStorage / GPU Decompression / GPUDirect

**DirectStorage 1.1+ (Nov 2022):**
- API on top of DX12 + NVMe that queues reads straight into GPU-accessible memory. GPU decompression (LZ4, GDeflate, zlib) runs in shaders on any DX12 SM 6.0 GPU; dedicated decompression hardware is optional.
- Intel measured ~7.88 GB/s decompressed bandwidth on their GPUs; on-die decompression avoids the CPU round-trip entirely and supports in-place decompression (no separate compressed/decompressed buffers).
- Requirements are deliberately low (any DX12 GPU); the "needs NVMe + DX12 Ultimate" restrictions you see in games are per-game policy, not API requirements.
- Custom-engine guidance from Microsoft: **batch many read requests** — small scattered requests don't saturate the pipeline; queue depth matters more than raw device speed.

**GPUDirect / peer-to-peer DMA on Windows:**
- NVIDIA GPUDirect P2P (direct GPU↔GPU DMA) and GPUDirect RDMA (NIC/storage→VRAM bypassing CPU) are **Linux-first**; on WDDM there is no user-mode P2P DMA equivalent.
- Windows equivalents: D3D12 multi-adapter with **cross-adapter resources/heaps** (one GPU accesses another's memory, but transfers are driver-managed bitblts, not raw DMA) and **CASO** (Cross-Adapter Resource Scan-out, Win11) to cut present copies on hybrid graphics.
- Demonstrated fast paths exist (e.g., RCCL-on-D3D12 cross-adapter AllReduce for multi-GPU vLLM on Windows/AMD), proving D3D12 cross-adapter is usable but with copies + explicit sync.
- **Relevance to Black Engine:** GPUDirect RDMA is a non-goal (Linux/datacenter); DirectStorage is the realistic Windows path to "storage → VRAM without CPU."

**Sources:** [DirectStorage 1.1 blog](https://devblogs.microsoft.com/directx/directstorage-1-1-now-available/), [Microsoft GDK DirectStorage overview](https://learn.microsoft.com/en-us/gaming/gdk/_content/gc/system/overviews/directstorage/directstorage-overview), [Intel DirectStorage article](https://www.intel.com/content/www/us/en/developer/articles/news/directstorage-on-intel-gpus.html), [Accelerating load times with GPU decompression](https://devblogs.microsoft.com/directx/directstorage/accelerating-load-times-for-directx-games-and-apps-with-directstorage-and-gpu-decompression/), [NVIDIA GPUDirect](https://developer.nvidia.com/gpudirect), [CASO (Microsoft Learn)](https://learn.microsoft.com/en-us/windows-hardware/drivers/display/supporting-caso).

### A3. DX12 Memory Residency Model & "Shared GPU Memory" Stutter

**Model:**
- DX12 resources are backed by **committed resources** (implicit residency) or **placed resources in heaps** (explicit). On Windows 10 1703+ (WDDM 2.1+/DX12 with the page-faulting memory model) the OS no longer pre-reserves everything: touching a non-resident resource causes a **GPU page fault** and the driver pages it in on demand.
- **Residency API:** `ID3D12Device::MakeResident` (blocks), `ID3D12Device3::EnqueueMakeResident` (async, no stall — the preferred form), `Evict` (a *promise* the resource won't be touched until re-resident), `ID3D12Device1::SetResidencyPriority` (CRITICAL/HIGH/NORMAL/LOW bands), and budget queries via `IDXGIAdapter3::QueryVideoMemoryInfo` + `RegisterVideoMemoryBudgetChangeNotificationEvent`.
- Commitment placement resources can carry `ALLOW_ONLY_TEMPORARY_RESIDENCY` / resident-only hints; committed resources give fine-grained per-resource eviction control (per AMD's D3D12MemoryAllocator docs).

**Why exceeding VRAM stutters (the WDDM page-fault path):**
1. When the app exceeds the local VRAM **budget**, WDDM demotes allocations to *non-local/shared memory* (i.e., system RAM backing, mirrored over PCIe).
2. GPU accesses to a demoted page traverse PCIe (~32–64 GB/s bus vs ~0.5–1 TB/s VRAM), and the demotion/promotion traffic itself competes with all other PCIe traffic.
3. Re-residency (page-in) happens synchronously in the driver on first touch unless pre-warmed with `EnqueueMakeResident` → mid-frame **hitches**, the classic "shared GPU memory" stutter visible in Task Manager's "Shared GPU Memory" graph.
4. "Periodic trim" proposals/specs in DirectX-Specs describe the OS evicting idle resources even without oversubscription — another source of unexpected hitches.

**How engines control it:**
- Budget awareness: query budget every frame (event-driven, not polled), keep committed allocation **under ~80–90% of the budget**, and treat `evicted`/`reservation` counters as telemetry.
- `SetResidencyPriority`: pin render targets, bindless descriptor heap pages, and per-frame buffers as CRITICAL; mark streamed textures/sparse tiles as LOW so the OS evicts them first.
- Manual streaming: `Evict` streamed-out mips, `EnqueueMakeResident` for streamed-in ones one or more frames before first use (pipelined, never in the same frame as first touch).
- Evict small heaps before large ones — a 4 GB eviction is a bigger PCIe storm than many small ones.
- Microsoft's D3D12 Residency Starter Library is the reference implementation of this loop.

**Sources:** [D3D12 Residency Starter Library](https://learn.microsoft.com/en-us/samples/microsoft/directx-graphics-samples/d3d12-residency-starter-library-win32/), [EnqueueMakeResident docs](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12device3-enqueuemakeresident), [Advanced API Performance: Memory and Resources](https://learn.microsoft.com/en-us/windows/win32/direct3d12/advanced-api-performance-memory-and-resources), [D3D12 Memory Allocator docs](https://gpuopen-librariesandsdks.github.io/D3D12MemoryAllocator/html/), [DirectX-Specs (periodic trim/residency proposals)](https://github.com/microsoft/DirectX-Specs), [SetResidencyPriority](https://learn.microsoft.com/en-us/windows/win32/api/d3d12_1/nf-d3d12_1-id3d12device1-setresidencypriority), [IDXGIAdapter3 budget APIs](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_4/nn-dxgi1_4-idxgiadapter3).

### A4. Unified Memory Research — What Transfers to Discrete Windows GPUs

- **HSA/SVM (shared virtual memory):** CPU and GPU share one coherent virtual address space; hardware enforces coherence via IOMMU/SVM page tables. On discrete Windows hardware, WDDM's shared-memory model is the pale consumer version — coherent but slow (PCIe traversal), no automatic fine-grained migration like AMD APU HSA.
- **NVIDIA CUDA Unified Memory (UM):** pages migrate on demand (4KB/2MB granularity) on GPU page faults; oversubscription works but page-fault migration requires TLB shootdowns and page-table updates — orders of magnitude slower than resident access. NVIDIA's own guidance (2021 blog): use `cudaMemAdvise`/`cudaMemPrefetchAsync` to shape migration; advises gave ~25% improvement at ~50% oversubscription but can *worsen* things with irregular access (arXiv 1910.09598). Research reports 22–78% gains from migration-aware scheduling at 125% oversubscription — i.e., UM is a *capacity* tool, not a performance tool.
- **Apple Metal unified memory:** CPU and GPU are on one SoC with one physical memory pool — "unified" is free hardware, not a software technique; nothing portable to discrete-GPU Windows machines except the *mental model* (allocate once, zero-copy between CPU and GPU where the hardware allows: on Windows that means `UPLOAD`/`READBACK` heap placements, and on AMD/iGPU APUs shared system memory directly).
- **What applies to Black Engine on discrete Windows:** not the migration machinery (driver-owned), but the *access-pattern discipline*: prefetch before use, separate hot (resident VRAM) from cold (RAM-backed) data, never let the working set exceed budget. WDDM page-faulting ≈ CUDA UM's worst-case path; engines must be explicit.

**Sources:** [Improving GPU Memory Oversubscription Performance (NVIDIA blog)](https://developer.nvidia.com/blog/improving-gpu-memory-oversubscription-performance/), [HSA Foundation SVM](https://www.hsafoundation.com/), [arXiv 1910.09598 — UM advise study](https://arxiv.org/abs/1910.09598).

### A5. Extending VRAM with System RAM — Actual Costs

**PCIe arithmetic (the hard floor):**
| Link | Aggregate x16 | Directional | vs. mid-range VRAM (~768 GB/s) |
|---|---|---|---|
| PCIe 4.0 x16 | ~32 GB/s | ~16 GB/s | ~2.1% of VRAM bandwidth |
| PCIe 5.0 x16 | ~64 GB/s | ~32 GB/s | ~4.2% of VRAM bandwidth |

Small transfers are far worse: a 4 KB random access over PCIe 4.0 realizes only a few hundred MB/s — bandwidth is only available in long streams. Latency (hundreds of ns to µs including driver) vs VRAM (~ns range).

**Viable techniques, ranked by realism:**
1. **Traditional streaming (evict/make-resident, A3):** the accepted approach. Cost is only paid on the transition; hot data stays in VRAM. Requires ≥1 frame of prefetch latency.
2. **Sparse/reserved resources backed by heap aliasing:** tile-based (texture/buffer) sparse resources let you allocate the *virtual* size of a 16K texture or huge world buffer while only resident tiles occupy real VRAM. VRAM footprint = actually-touched tiles; the "extension" is that untouchable tiles simply don't exist. This is how UE Nanite-style geometry and virtual texturing work. Costs: tile-table updates, page-fault latency on miss if not prefetched, plus per-tile granularity overhead (64KB texture tiles / 64MB min heap granularity on some hardware).
3. **Manual residency + cluster/asset streaming (a Nanite/MegaTexture-style "anything fits" illusion):** engine-owned LRU over heaps, `EnqueueMakeResident` pipelined 2+ frames ahead. Effectively unlimited content size at the cost of streaming bandwidth and prefetch scheduling.
4. **True WDDM shared-memory oversubscription (let the driver page):** works but stutters (A3). Not recommended as primary strategy; acceptable as a safety valve with `SetResidencyPriority` shaping what gets demoted.
5. **CUDA-style UM page migration:** driver-controlled in graphics APIs; effectively the same as (4) with worse granularity. Not applicable to D3D12 graphics apps.

**Verdict:** there is no magic VRAM extender; the effective techniques all converge on the same design — *explicit, engine-owned streaming with sparse resources for the huge virtual address spaces*, keeping the true working set within VRAM. ReBAR/DirectStorage make the streaming pipe cheaper but don't change the 2–4% bandwidth ratio.

**Sources:** PCIe numbers per PCI-SIG ([PCIe 4.0/5.0 specifications](https://pcisig.com/specifications)); small-transfer latency analysis ([Tsugrii, "PCIe Latency Limits GPU Performance"](https://tsugut.blog/2024/03/26/pcie-latency-limits-gpu-performance/)); [D3D12 Sparse Resources docs](https://learn.microsoft.com/en-us/windows/win32/direct3d12/sparse-resources), [Tier 2/3 sparse feature matrix](https://learn.microsoft.com/en-us/windows/win32/direct3d12/sparse-resources#sparse-graphics-features-tiers).

---

## AREA B — NATIVE UPSCALER SUPPORT

### B1. DLSS (NVIDIA, SDK-redistributed, closed)

**Architecture & versions:**
- DLSS runs as a closed binary (`nvngx_dlss.dll` / `nvngx_dlssg.dll`) invoked through **NGX** (`NVSDK_NGX_D3D12_Init`, feature query, per-frame parameter sets). The DLSS 4.x era (Jan 2025) introduced the **transformer model** (DLAA/DLSS-SR quality jump) and Multi Frame Generation; SDK 310.x+ and requires R5xx+ drivers.
- SDK lives at [github.com/NVIDIA-RTX/DLSS](https://github.com/NVIDIA-RTX/DLSS) — headers + prebuilt closed DLLs + 80-page programming guide (Rev 3.7.0+). SDK **download requires NVIDIA developer program registration** (NVIDIA's stated reason: global export restrictions).
- **The DLLs are redistributed by applications** under the NVIDIA RTX SDKs License (Jan 2023 PDF): bundling `nvngx*.dll` with your app is permitted, with conditions (no reverse engineering, NVIDIA-GPU use only, NVIDIA retains OTA-update rights via GeForce Experience/NVIDIA App).

**Super Resolution integration inputs (per DLSS Programming Guide):**
- Color buffer at render resolution, output buffer at display resolution, **motion vectors** (normalized per-pixel; custom formats must be converted; scale configured via `NGX_Parameter_MV_Scale_X/Y`), **camera jitter** (`NGX_Parameter_Jitter_Offset_X/Y`, engine applies the same jitter to its projection matrix, typically Halton(2,3)), reset flag on camera cuts/teleports. Optional: transparency mask, exposure texture, depth (required for Ray Reconstruction), indicator mask for UI regions.
- Engine-side needs: jitter injection into the projection, correct prev/current unjittered matrices for MV generation, history reset plumbing.

**Frame Generation:**
- DLSS 3 FG (RTX 40): AI model consumes game MVs/depth **plus an optical-flow field computed by the dedicated OFA hardware** in Ada. Streamline integration min driver 527.64+.
- DLSS 4 MFG (RTX 50, also on 40-series): transformer model **no longer uses the OFA accelerator**. RTX 30 and older remain unsupported (FG needs Ada/Blackwell features).
- Recommended integration path is **NVIDIA Streamline** ([ProgrammingGuideDLSS.md](https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideDLSS.md)) — open-source framework that abstracts NGX resource interop, but note Streamline itself is third-party code (though it's NVIDIA's own; SDK-side, not engine-side).

**Zero-third-party-code implication:** DLSS = closed SDK DLLs + NVIDIA license + developer-portal gate. It cannot be self-developed; it can only be *vendored*. It is strictly incompatible with a hard zero-third-party rule unless that rule has a licensed-binary exception.

### B2. FSR 3 / XeSS / TSR

**FSR 3 / 3.1 (AMD, open source):**
- Full C/C++ and HLSL source on [GPUOpen](https://gpuopen.com/fidelityfx-super-resolution-3) / GitHub, permissive license (MIT). Includes temporal upscaler + frame generation with an optical flow implementation; **FSR 3.1 decoupled the upscaler from frame generation** and improved quality to within striking distance of DLSS (Digital Foundry July 2024 face-off: DLSS still leads, FSR 3.1 narrowed the gap; XeSS close on quality).
- Inputs mirror DLSS: color, motion vectors, jitter offsets, depth, exposure, reset. Has a plug-in style "host interface" but no closed binaries; builds from source in-engine. Proven in custom engines and ported to WebGPU ([pmndrs/upscaler](https://github.com/pmndrs/upscaler)) — strong evidence it is embeddable with modest abstraction.
- License caveat: FFX framework is permissive but it *is* AMD-authored third-party code; vendoring it means accepting its codebase, not writing your own.

**XeSS (Intel):**
- Temporal upscaler via [Intel XeSS SDK](https://github.com/intel/xess); DP4a shader path runs on any vendor's GPU (AMD/NVIDIA), XMX path is Intel Arc-only and faster. Historically shipped as a **closed prebuilt library** (`libxess.dll`) even though the DP4a path is "open"; Intel announced open-sourcing plans in 2025 — verify current repo state before relying on it.
- Same input contract as DLSS/FSR (color, MVs, jitter, depth, reset), which is why engines that build one generic temporal-upscaler interface get all three nearly free.

**UE5 TSR (Epic):**
- Open (in the sense that the source ships with UE5, permissive-ish EULA for use *inside* UE projects — reuse outside UE requires care) temporal upscaler, CPU-free (pure shader), designed for arbitrary hardware. Runs after DOF in the UE chain. Engine code can be studied (it is the best public reference for production-grade temporal upscaler engineering: history rejection, velocity clipping, UI-safe areas) but wholesale extraction outside UE is a licensing question, not a technical one.

### B3. What "Native Support" Means Architecturally

Any temporal upscaler (DLSS/FSR3/XeSS/TSR or self-developed) requires these engine features. This is the real work; the upscaler itself is the smaller part:

1. **Jitter pipeline:** Halton(2,3) (8–16 samples) sub-pixel offsets applied to the *projection* matrix (not view translation); jitter value passed to the upscaler each frame; MV generation must use **unjittered** previous/current matrices with the jitter difference accounted for (two standard conventions: include-jitter-delta or exclude — pick one, document it; DLSS exposes the choice via `NGX_Parameter_MV_Jitter_Separation`-style flags).
2. **Motion vector correctness:** screen-space per-pixel MVs, pixel-accurate, with velocity for particles/transparency/RTEs either authored (velocity buffer) or gracefully degraded (variance-clip fallback); camera-cut/teleport/reset signaling; dynamic resolution scale must keep jitter + mip bias in sync.
3. **History buffer management:** ping-pong history, neighborhood clamp/clip (variance clipping), disocclusion rejection, responsive-mask support.
4. **Mip bias:** bias ≈ `log2(renderScale)` (e.g., −1.0 at 50% internal res) so textures aren't oversharpened at low internal res; per-material override hooks for alpha-tested geometry.
5. **UI handling:** render UI *after* upscale without jitter, or use indicator masks (DLSS) / UI-safe regions (FSR) so HUD text isn't smeared.
6. **Exposure & post chain ordering:** pass exposure to the upscaler; upscale before effects that alias (or feed the upscaler everything downstream, TSR-style).

### B4. Driver-Provided vs SDK-Redistributed vs Open Source (the zero-third-party nuance)

| Upscaler | Delivery | License / gate | Zero-third-party compliant? |
|---|---|---|---|
| DLSS SR/RR/FG | App-redistributed closed DLLs (`nvngx*.dll`) via NGX; **models run on NVIDIA driver/SDK runtime** | NVIDIA RTX SDK license; developer-program gated SDK download; NVIDIA OTA model updates | No — closed binary vendoring, mandatory |
| DLSS-DLAA | Same as above | Same | No |
| FSR 3/3.1 (FSR3-FG) | Open source (GitHub/GPUOpen) | MIT-like permissive | No if vendored as-is; **Yes if engine re-implements from study** (license permits derivation, but it's still AMD's code) |
| XeSS | Closed lib (`libxess.dll`), XMX/DP4a | Intel SDK EULA; open-sourcing announced 2025 — verify repo | No (binary), borderline if open-sourced |
| UE TSR | Source in UE5 | UE EULA — in-engine use | Outside UE: licensing gray; study-reference only |
| Self-developed TAAU/TSR-style | Engine-internal | Own code | **Fully compliant** |

**State of the art in open temporal upscalers (2024–2026):**
- **AMD FSR 3.1** is the reference open implementation (upscaler + optical flow + frame gen, MIT).
- **Arm ASR** (Accuracy Super Resolution, announced July 2024, GDC 2025 demo): open-source, built on FSR 2 framework, platform-agnostic/mobile-optimized — up to 53% FPS gains claimed on mobile with lower power. Useful as a second reference implementation.
- Community ports (pmndrs WebGPU FSR port) prove the algorithm family is tractable without vendor SDKs.
- A **self-developed** path means implementing: jittered render + velocity + depth → variance-clipped history reprojection (YCoCg-space clipping is the standard) → disocclusion heuristics → final sharpen. That is a well-understood algorithm family (SMAA T2x → TAA → FSR 2 lineage; Yang et al. 2020 survey covers the literature). A competent single-developer TAA with good history rejection is a 3–6 month project; matching FSR 3.1 *quality* (edge stability under thin geometry, disocclusion ghosts, specular) is much harder — expect FSR-2-grade, not DLSS-4-grade, output. DLSS-class quality now requires trained neural networks (transformer-era), which is realistically out of scope for a solo project.

**Sources:** [DLSS SDK](https://github.com/NVIDIA-RTX/DLSS), [DLSS Programming Guide](https://developer.nvidia.com/dlss), [Streamline DLSS guide](https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideDLSS.md), [Streamline DLSS-G guide](https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideDLSS_G.md), [NVIDIA DLSS 4 announcement](https://www.nvidia.com/en-us/geforce/news/dlss4-multi-frame-generation-ai-innovations/), [NVIDIA RTX SDKs License (Jan 2023)](https://developer.download.nvidia.com/gameworks/NVIDIA-RTX-SDKs-License-23Jan2023.pdf), [FSR 3 (GPUOpen)](https://gpuopen.com/fidelityfx-super-resolution-3), [FSR upscaling (GPUOpen)](https://gpuopen.com/amd-fsr-upscaling), [XeSS SDK](https://github.com/intel/xess), [UE5 TSR docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/temporal-super-resolution-in-unreal-engine), [pmndrs/upscaler](https://github.com/pmndrs/upscaler), [Arm ASR](https://developer.arm.com/downloads/-/arm-accuracy-super-resolution), [Yang et al., Survey of Temporal Antialiasing Techniques (2020)](https://www.researchgate.net/publication/340492908_A_Survey_of_Temporal_Antialiasing_Techniques), [TAA jitter/Halton references](https://en.wikipedia.org/wiki/Temporal_anti-aliasing), [Panos Karabelas TAA starter pack](https://panoskarabelas.com/blog/).

---

## MEMORY OPPORTUNITIES FOR BLACK ENGINE (ranked)

1. **Explicit residency manager (highest value, pure first-party):** budget-aware allocator (target ≤85% of `QueryVideoMemoryInfo` budget), `SetResidencyPriority` bands (CRITICAL: swapchain-adjacent, descriptor heaps, per-frame buffers / LOW: streamed mips, sparse tiles), `EnqueueMakeResident` pipelined 2+ frames before first touch, `Evict` on stream-out. Zero third-party code, eliminates the dominant cause of DX12 stutter. *Sources: A3.*
2. **Sparse resources for huge virtual worlds:** tile-based sparse textures/buffers give "unlimited" content address space at real-VRAM cost of touched tiles only. Requires engine tile-table streaming. *Sources: A5.*
3. **DirectStorage 1.1 with GPU decompression:** storage → VRAM path, CPU decompression eliminated, GDeflate/LZ4 in-shader. Requires request-batching discipline. First-party-friendly (it's a Windows API, not a vendored lib). *Sources: A2.*
4. **ReBAR/SAM awareness:** free but driver-controlled; ensure allocations don't fight the 256 MB legacy window (use ≥256MB alignment-friendly upload patterns); don't build features assuming it's enabled. *Sources: A1.*
5. **APU/shared-memory fast path:** detect iGPU/APU (and laptops with shared memory) and use `CPU_VISIBLE`-style shared allocations directly instead of upload-copy ping-pong — the one place Windows "unified memory" is genuinely cheap. *Sources: A3, A4.*
6. **Rejected:** driver-managed shared-memory oversubscription as a designed feature (stutter, no control — safety valve only); GPUDirect P2P on Windows (not exposed); CUDA-style UM (not applicable to graphics).

## UPSCALER STRATEGY (ranked)

1. **Build the universal temporal-upscaler substrate first:** jitter injection (Halton(2,3)), unjittered prev/current matrix MVs with documented convention, history reset plumbing, exposure, mip bias = log2(scale), post-upscale UI. This substrate is required by *every* path and is fully first-party regardless of final choice.
2. **Self-developed TAAU-grade upscaler as the default path** (satisfies zero-third-party-code): variance-clip history reprojection, guided by UE TSR and FSR 2 as study references. Realistic target: FSR-2-grade quality. This is the only path with zero external code.
3. **Optional, clearly-fenced vendor path (requires a rule exception):** FSR 3.1 upscaler vendored under its permissive license as a build-time option behind the engine's upscaler interface; DLSS only if the zero-third-party rule admits NVIDIA's licensed redistributable DLLs (gate: NVIDIA developer program, closed DLL, NVIDIA-GPU-only).
4. **Frame generation:** defer entirely. Open path (FSR3-FG) is heavy AMD framework code; DLSS-FG requires Ada+ + closed NGX. Neither fits the rule now; the substrate (MVs, jitter) already anticipates it.
5. **Neural upscaling remains an open research question:** start by measuring a first-party non-neural baseline; assess training data, compute, inference cost and legal constraints before deciding whether a small first-party model is practical. Neither DLSS-class quality nor a shader-only ceiling is established. See the PSSR primary-source analysis in `18-pssr-deep.md`.

---

*Prepared for Black Engine research series; see also 01-geometry-virtualization-sota.md (sparse geometry overlap) and 02-dynamic-gi-sota.md (GI history handling interacts with upscaler reset semantics).*
