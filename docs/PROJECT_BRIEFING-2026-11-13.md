# ⬛ BLACK ENGINE — FULL PROJECT BRIEFING
> Prepared 2026-11-13 for the Director. Self-contained: everything a reader needs to understand what Black Engine is, what is **real and verified today**, and where it is going.

---

## THE ONE-PARAGRAPH PITCH

**Black Engine (BE)** is the first truly open-source engine with **virtualized geometry** (Black-Mesh) and **dynamic global illumination** (Black-Horizon). It contains **zero third-party code** — ever. It is built **potato-first**: the default optimization target is 4GB-VRAM / integrated-GPU laptops, not the RTX 4090. It targets **< 5 MB compiled** for the full rendering core, is designed to be **learnable in an afternoon**, and is MIT-licensed **to the last byte**. And it is being built the unprecedented way: **by an AI agent fleet under one human Director** — the first AAA-class engine constructed that way, stated openly.

**The positioning:** Unreal is source-available, not open. Godot is open but has *neither* virtualized geometry (proposal #2793 open since 2021) nor dynamic GI. **The intersection of "truly open-source" and "Nanite/Lumen-class technology" is empty. Black Engine fills it.**

---

## ARTICLE ZERO — THE DEPENDENCY RULE

**Black Engine contains no third-party code. Ever.**

- The dependency graph has exactly **one node**: the engine itself.
- The only permitted externals are the **platform itself**: OS APIs, D3D12/Vulkan, GPU drivers, and the OS-provided shader compiler (`d3dcompiler_47.dll` — already on every Windows machine; we ship nothing).
- Everything between the OS and the pixels is Black-native: math, memory, mesh processing, asset formats, compression, audio, UI.
- Consequences: megabyte-scale binaries, instant startup, no CVE treadmill, no license audits, no supply chain — **because the supply chain is the fleet.**

---

## THE FIVE PILLARS

1. **Invented, not assembled.** We don't clone Nanite or Lumen; we research the questions Epic didn't try, measure, and publish. When real-time graphics is discussed in 2030, Black papers get cited.
2. **Potato-first.** The default optimization target is the GTX 1650 / integrated-GPU tier, grading *up* to high-end. Epic optimizes for the 4090 and degrades down; we go the other direction. Nobody else in the industry does this.
3. **Lighter than the lightest.** Full rendering core: **< 5 MB compiled, < 100 ms cold init**, every allocation owned by a Black allocator, RAM/VRAM reported per subsystem.
4. **Learnable in an afternoon.** If a concept needs a tutorial video, the API failed. The number of public API entry points only ever shrinks or stays flat unless the Director approves growth.
5. **Open to the last byte.** MIT license, everything. The moat is not secrecy — it's being **first + smallest + easiest + lowest-end-capable simultaneously.**

---

## WHAT IS REAL TODAY (verified, not promised)

Everything below is implemented, committed, and tested. The project distinguishes ruthlessly between *implemented* (code exists), *verified* (ran end-to-end), and *planned*. Nothing in this section is aspirational.

### Core engine (C++23, CMake, Visual Studio 2026 toolchain)
- **BlackMath** — first-party row-major linear algebra (vectors, matrices, right-handed view space, D3D [0,1] depth projection). No DirectXMath. CPU-tested.
- **Free-fly camera** — perspective camera state, WASD/Space/Ctrl movement, raw-input and compatibility mouse-look, touchpad toggle. CPU-tested; user-verified live.
- **Geometry validation** — shared CPU-only validation: vertex data, triangle-list counts, buffer-size limits, index bounds. Runs before any GPU upload. CPU-tested.
- **Scene system** — validated scene container with **generation-checked entity handles** (stale handles can never mutate the wrong slot), add/update/remove/enumerate, and a **revision counter** for cheap change detection. CPU-tested.
- **Deferred GPU retirement** — a dependency-free, CPU-testable policy module: GPU mesh buffers a scene change stops using are *retired* (fence-tagged) and released lazily once the GPU fence proves submitted command lists no longer reference them. **Scene updates never stall the frame.**
- **Extracted renderer module** — `black::Renderer` behind a pimpl interface: the application owns window/input/camera/scene and calls `Render(const Scene&)`. The public engine header contains zero platform-GPU includes.
- **The RHI contract (v1.3, frozen and CPU-tested)** — `engine/rhi/`: a backend-agnostic device/encoder/retirement interface with generation-checked handles, six registered API families, five honest capability tiers, and a version-to-tier mapping locked by tests. Unmigrated families report their absence through the factory — never a fake device.
- **Three GPU backends migrated and verified against the same contract:**
  - **Direct3D 12** (backend #1): user-verified through the RHI path.
  - **Vulkan 1.3** (backend #2): dynamic rendering (no legacy render passes), loader loaded dynamically, **GLSL→SPIR-V compiled at build time via glslc** (offline DDC model — the tool is build-time only; nothing third-party ships or runs inside the engine). Win32-surface ABI subset declared first-party.
  - **OpenGL 4.6 core** (backend #3): first-party WGL bootstrap with honest version fallback, driver-compiled GLSL, default-framebuffer rendering, UBO push-constant emulation.
  - Every backend implements the identical semantics: fence-tagged deferred retirement inside the backend, generation-checked slot tables, one command-encoder surface. Registered but unmigrated (reporting absence honestly): OpenGL ES, WebGPU, WebGL.
- **Multi-backend verification matrix (all green):**

| Backend | Automated (headless 30-frame suite, hidden window) | Human visual flight test |
|---|---|---|
| Direct3D 12 | ✅ | ✅ Director-verified |
| Vulkan | ✅ | ✅ Director-verified |
| OpenGL | ✅ | ✅ Director-verified |

- **Per-process diagnostics** — the window title reports the backend name, window size, frames presented per second (0 when idle: the render is dirty-gated, by design), and **GPU utilization + dedicated VRAM from Windows PDH counters filtered to the engine's own process ID**, plus private-commit RAM. No other process's usage is ever included.
- **Brand identity** — the Black Cube logo (director-chosen from generated concepts) exists as a hand-traced exact SVG (99.89% pixel-verified) and is embedded as a multi-size application icon via Win32 resources.
- **Comfort features as contracts** — inverted-Y look toggle (I key, announced in the title), backend selection via `BLACK_ENGINE_BACKEND` environment variable, Release and Debug builds verified. GPU state (device, swap chain, command queue, fences, pipeline, mesh cache, retirement) is fully encapsulated.
- **Per-process diagnostics** — the window title reports FPS (frames actually presented — honest 0 when idle) plus **GPU utilization and dedicated VRAM from Windows PDH counters filtered to the engine's own process ID**, and private-commit RAM. Other apps' usage is never included.
- **Process-lifetime correctness** — fence-safe resource retirement on resize/shutdown; non-blocking sweeps during normal frames.

### Verification state (as of 2026-11-13, night)
- **11/11 test suites passing in both Debug and Release** — including per-backend suites that create real devices and render 30 frames through the full acquire/render/present path in a hidden window.
- Release build clean under `/W4 /permissive-`.
- **The Director visually flew the demo on all three backends** — live scene updates (M/N), camera look, movement, resize — on the same machine, same window, same renderer.
- Hardware so far: NVIDIA RTX 4060 Laptop GPU. The potato-first reference tier (GTX 1650 / iGPU) is a *verification requirement for later milestones*, never assumed. Pixel-readback assertions inside the backend suites are the next hardening step.
- Debugging culture on display: a "laggy vertical movement" report was root-caused to **Windows IME interference** (Ctrl+Space toggles IMEs; Space commits candidates) — fixed by detaching the IME and polling `GetAsyncKeyState`; an "inverted controls" report turned out to be Unreal-muscle-memory, and became a preference toggle instead of a "fix".

### Working demo
A native D3D12 window rendering vertex-colored indexed cube meshes with **live scene mutation** — press M to move an object, N to add/remove a third instance, full free-fly camera, VSync'd, event-driven idle (zero busy-waiting). One GPU mesh shared across multiple transforms; scene→GPU reconciliation on revision change.

### Research arsenal (already banked)
- **20+ state-of-the-art research briefs** in `research/`: virtualized geometry SOTA, dynamic GI SOTA, memory/upscaling, physics, characters, materials, reflections, shadows/terrain, audio/VFX.
- **Deep dives**: Nanite (Karis tessellation series + Bevy implementation ledger), Lumen (SIGGRAPH 2022 deck fully read — card recipe, two-level radiance cache, PS5 budgets), DDGI internals (RTXGI workloads, relocation, occlusion culling lineage), GigaVoxels (full read; corrected a false interpretation about sparse texture bindings, documented CDP overhead and race), PSSR (Intel 2026, fully extracted), hardware virtual texturing (300× binding disparity measured from paper).
- **SIGGRAPH Advances index 2006–2026** — every year catalogued in JSON, cross-referenced for the subsystem research doctrine.
- A **gap map** of honest openings where Epic's approach may be beaten.

### Engineering discipline (inherited, audited)
- **Refuse, don't fake.** An unimplemented feature reports its absence. A number that can't be measured isn't displayed. (Founding precedent: a fake speed-test number was discovered → the feature was *removed* rather than faked.)
- **Contracts first.** Subsystem boundaries are written as contracts before subsystems exist.
- **War-story comments.** Every non-obvious constant carries the failure that motivated it.
- **Git history** began 2026-11-13 with clean logical commits; docs (README, status, dated handoffs, master plan) are maintained as the source of truth for every session.

---

## THE GRAPHICS API ROADMAP (Director directive: the floor is "everything")

Sequenced deliberately, never accidentally broad:

1. **D3D12** — founding backend, migrated and user-verified.
2. **RHI contract — DONE (v1.3, frozen and CPU-tested)**: the backend-agnostic device/encoder/retirement contract, re-homing D3D12 as backend #1.
3. **Vulkan 1.3 — migrated** (dynamic rendering, build-time GLSL→SPIR-V via glslc, headless-verified on hardware).
4. **OpenGL 4.6 — migrated** (first-party WGL bootstrap, driver-compiled GLSL, headless-verified).
5. **Still queued**: OpenGL ES, WebGPU, WebGL (registry entries with honest tiers; hosting decisions pending), D3D11 fallback tier, and the ancient D3D9/10 long-tail tier — potato-first taken to its logical extreme.

Rule: each backend implements the same RHI contract or documents its feature tier honestly. Breadth never dilutes the contracts.

---

## THE BLACK SERIES TAXONOMY (the system family)

| Codename | Domain | Status |
|:---|:---|:---|
| **Black-Mesh (BM)** | Virtualized micro-mesh geometry, continuous cluster LOD — *our Nanite* | 🎯 Year 1 crown (RHI Crown-tier prerequisites shipped) |
| **Black-Horizon (BH)** | Dynamic real-time global illumination — *our Lumen* | Year 2 crown |
| **Black-Upscale (BU)** | Native temporal upscaler (DLSS/FSR replacement, excluded by Article Zero) + universal upscaler substrate shared with BM's subpixel LOD hiding | Substrate Year 1, upscaler Year 2 |
| **Black-Rupture (BR)** | Physics: stress-solver-first fracture, deterministic replay | Year 3 |
| **Black-Matter (BX)** | GPU particles & volumetric VFX — 1M particles on integrated GPUs | Year 3 |
| **Black-Track / Black-Echo / Black-Mind / Black-Canvas** | Neural face tracking, TTS, co-host cognition, broadcast compositor — live in **Blackstream**, the studio app built on BE | Blackstream roadmap |
| **The Armilary toys** | ChronoGhost, NeuralCrowd, WormholeSync, AegisBond, NeuroDirector, Collapse-GI, Neural-Chrono Warp… each becomes a standalone research demo | Beyond |

---

## THE RESEARCH DOCTRINE (how we beat Epic at their own game)

**We do not follow Epic. Every subsystem is an open research question.** Epic's choices carry 30 years of constraints (backward compatibility, editor legacy, PS4-era targets). For each subsystem: *read* UE's actual source (ideas legal, code never taken — Article Zero makes it moot), *question* what they didn't try, *spike* the alternative with a measurable prototype, *adopt only what the numbers prove* — including verdicts that say "Epic's way wins."

Samples from the open-questions table:

| Subsystem | Epic's way | Our open question |
|---|---|---|
| Geometry (BM) | Nanite: triangle clusters → DAG, software-raster visibility buffer | Beyond triangles — quadric/implicit field clusters, wave-aggregated raster atomics (−97% contention, measured in UE's own WaveOpUtil study) |
| GI (BH) | Lumen: SDF tracing + surface cache + probes | Can probe occlusion be replaced analytically? Final-gather caching tricks Epic abandoned? BH and shadows **share one SDF structure — zero extra cost** |
| Physics (BR) | Chaos rigid bodies | Stress-solver-first fracture — breaks where forces actually go; deterministic replay |
| Particles (BX) | Niagara graphs | Fixed-function "energy archetypes"; 1M particles on integrated GPUs |
| Asset pipeline | Cook-step binary | Live-loadable `.bsx`: no cook, no editor round-trip, text-diffable |
| Frame orchestration | Task graph + tick groups | Frame graph as *data*: passes declare, scheduler resolves; async PSO precache |
| AI (in-engine) | Behavior trees, EQS | LLM-affective driven agents, autonomic nervous system model — no Epic equivalent exists |

---

## THE ROADMAP

- **Year 1 — Foundation & Black-Mesh.** Engine skeleton (allocators, frame graph written contract-first, `BlackEngine_Diagnose()`), then five measured BM research spikes (cluster builder → cluster DAG → GPU culling + indirect draw → visibility buffer + material resolve → virtual memory paging). **Exit gate: ≥ 10M triangles, zero manual LODs, stable frame time on the potato reference tier.** Then integration: `.bsx` import, background cluster streaming, cluster debug view — and ⛳ **the first "holy crap" public demo.**
- **Year 2 — Black-Horizon.** SDF scene representation shared with BM's clusters (contract decided in Phase 1.0 so the two systems share structures), soft shadows + AO + single-bounce gather, surface-cache radiance for multi-bounce, probe fallback tier for integrated GPUs. ⛳ Fully dynamic lighting, no lightmaps, stable on GTX 1650.
- **Year 3 — Physics, VFX, tooling, ecosystem.** Black-Rupture, Black-Matter, asset CLI, hot-reload, the API-polish pass — and the **Black Engine MCP server**: *every editor capability accessible to AI agents* (inspect/change scenes, assets, materials, lighting, camera, run/test experiences, read diagnostics). AI access designed into the editor from the start, not bolted on.
- **Beyond — the Armilary toys.** Each a standalone research demo, each a paper that makes history.
- **Graphics backends** — per the API strategy above: RHI → Vulkan → D3D11 → ancient tier, threaded through the years.

---

## THE ORGANIZATION: AN AI FLEET UNDER ONE DIRECTOR

| Role | Owner | Scope |
|---|---|---|
| **Director** | Kiacoder (human) | Vision, taste, demo reviews, priority calls, the "this feels wrong" veto |
| **Contract Owner** | Lead AI session | Owns all contracts, arbitrates collisions between parallel agents, merges to main |
| **BM / BH Agents** | Parallel AI agents | Spike & integration work, never editing outside their contract boundary |
| **Verification Agent** | Parallel AI agent | Benchmarks and claim-testing against every merge |

Fleet rules: agents never edit outside their contract; every merge ships benchmarks + a verification-table row; small verified increments only (a huge unverified batch is a rejection, not a merge); spike work writes a *report* — question, method, measurement, verdict — not just code.

---

## THE LAUNCH STRATEGY

- **Private until the Phase 1.2 demo.** Hype with evidence beats hype with promises. The repo goes public with a working ≥10M-triangle demo, spike reports, and benchmark tables — not a skeleton.
- MIT from the first public commit. Positioning: *"The first truly open-source engine with virtualized geometry and dynamic global illumination."*
- Built the unprecedented way, stated openly: *the first AAA-class engine built by an AI fleet under one human director.* That's not a secret — it's a second first.

## THE NON-GOALS (constitutionally protected)

- ❌ Overtaking UE/Godot in general adoption this decade — take the tech crown, dominate the niche, let the flywheel turn.
- ❌ Third-party middleware, ever.
- ❌ Feature growth beyond contracts before the current crown is verified.
- ❌ Calling anything "production-ready" from a viewer render alone.

---

*Black Engine is a project of the Black Series (BE = engine · BS = Blackstream studio · BK = Blackout Kit tooling). Director: Kiacoder (Kiarash Zare). Built by the ZCode agent fleet. Constitution ratified 2026-11-07; this briefing reflects state as of 2026-11-13.*
