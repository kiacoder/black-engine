# ⬛ BLACK ENGINE — FULL PROJECT BRIEFING
> Strategy briefing prepared 2026-11-13; **implementation and verification sections refreshed 2026-11-14** and cross-checked against the worktree, git history, and CTest. Vision, pillars, research doctrine, and roadmap below are strategy, not shipped-feature claims. Live state: [`CURRENT_STATUS.md`](../../CURRENT_STATUS.md), [`BACKEND_OPEN_TASKS.md`](../../BACKEND_OPEN_TASKS.md), [`HANDOFF-2026-11-14.md`](../handoffs/HANDOFF-2026-11-14.md).

---

## THE ONE-PARAGRAPH PITCH

**Black Engine (BE)** is an open-source engine *foundation* researching **virtualized geometry** (Black-Mesh) and **dynamic global illumination** (Black-Horizon) — those two systems are roadmap goals, not shipped features. It ships **zero third-party runtime code** (Article Zero). It is built **potato-first**: the default optimization target is 4GB-VRAM / integrated-GPU laptops, not the RTX 4090. It targets **< 5 MB compiled** for the full rendering core, is designed to be **learnable in an afternoon**, and is MIT-licensed **to the last byte**. And it is being built the unprecedented way: **by an AI agent fleet under one human Director** — the first AAA-class engine constructed that way, stated openly.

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

## WHAT IS REAL (current implementation, refreshed 2026-11-14)

Status words are strict: *implemented* = code exists; *verified* = ran end-to-end; *planned* = neither. Everything below is implemented and verified to the degree stated.

### Core engine (C++23, CMake, Visual Studio 2026 toolchain)
- **BlackMath** — first-party row-major linear algebra (vectors, matrices, right-handed view space, D3D [0,1] depth projection). CPU-tested.
- **Free-fly camera** — perspective state, WASD/Space/Ctrl movement, raw-input and compatibility mouse-look, inverted-Y toggle (I key). CPU-tested; user-verified live.
- **Geometry validation** — shared CPU-only validation of vertex data, triangle-list counts, buffer-size limits and index bounds before any GPU upload. CPU-tested.
- **Scene system** — generation-checked entity handles, add/update/remove/enumerate, and **classified revisions** (overall, structure, mesh, transform) with a dedicated `UpdateTransform`. Transform-only changes refresh cached transforms without full reconciliation; structural/mesh changes reconcile GPU resources by `shared_ptr` ownership identity. CPU-tested plus a dedicated renderer-scene regression suite.
- **Deferred GPU retirement** — a dependency-free CPU-testable policy module. On the verified native paths retired GPU buffers are fence-tagged and released lazily; lower-tier/browser backends use documented lifetime mechanisms instead (contract v1.6). Never a silent substitute.
- **Extracted renderer module** — `black::Renderer` behind a pimpl interface; the public engine header contains zero platform-GPU includes.
- **The RHI contract (v1.6, 2026-11-14)** — `engine/rhi/`: a backend-agnostic device/encoder surface with generation-checked handles, six registered API families, five honest capability tiers, and a version→tier mapping locked by tests. Unmigrated families report absence through the factory — never a fake device. v1.6 is a documentation clarification; no device surface changed.
- **Eight backend implementations across five of six registered families:**
  - Native Windows: **Direct3D 12** (founding, user-verified), **Direct3D 11** (FL 11_1→10_0 cascade), **Direct3D 9** (Minimal reduced path), **Vulkan 1.3** (dynamic rendering, build-time GLSL→SPIR-V), **OpenGL 4.6 core** (driver-compiled GLSL).
  - Browser/WASM: **WebGL 2.0** (Classic), **WebGL 1.0** (Minimal), **WebGPU** (Modern; first-party C ABI + `--js-library` shim on `navigator.gpu` — the Dawn-derived emdawnwebgpu port is forbidden and unused).
  - **OpenGL ES remains unmigrated** (Android/EGL device verification pending). D3D10-class hardware is served by the D3D11 feature-level fallback; there is no standalone D3D10 runtime backend.
  - All backends implement the same `IDevice` surface; retirement/sync mechanisms vary by backend and are documented honestly rather than assumed identical.
- **Per-process diagnostics** — title reports backend, size, presented FPS (0 when idle: dirty-gated), plus process-filtered GPU utilization/VRAM where Windows counters are available and private-commit RAM. These are process counters, not GPU timestamps.

### Verification state (2026-11-14)
- **CTest: 18 registered, 17 enabled passed, 1 disabled in both Debug and Release** (`rhi_vulkan_igpu` disabled with evidence: Intel Vulkan driver segfault). Debug and Release builds clean under `/W4 /permissive-`.
- Native suites assert **rendered pixels** (centroid + corner); browser hosts verify pixels through first-party CDP drivers. Director visual passes recorded for D3D12, Vulkan, OpenGL, WebGL 2.0 and WebGPU; D3D11, D3D9 and WebGL 1.0 demo passes remain open.
- Hardware: NVIDIA RTX 4060 Laptop GPU primarily, plus Intel UHD functional pixel verification for D3D12/OpenGL/D3D9. GTX 1650, AMD, Linux Vulkan, and GPU-timestamp performance remain unverified.
- **Measured optimization work (Phase B):** 4.5 redundant VB/IB bind skip merged with mixed verdict; **4.8 transform-only fast path** (D3D12 20k mutation p50 4.309 → 1.740 ms, ~59.6% lower); **4.9 owner-keyed reconciliation** (3k unique-mesh churn 3.175 → 1.633 ms, ~48.6% lower); the synchronous 4.1 staging experiment was measured slower and **reverted**. Numbers are CPU wall time only — no GPU-time claim. See [`BACKEND_OPEN_TASKS.md`](../../BACKEND_OPEN_TASKS.md) for methodology and limits.
- Debugging culture on display: a "laggy vertical movement" report was root-caused to **Windows IME interference** (Ctrl+Space toggles IMEs; Space commits candidates) — fixed by detaching the IME and polling `GetAsyncKeyState`; an "inverted controls" report turned out to be Unreal muscle memory and became a preference toggle instead of a "fix".

### Working demo
A native window rendering vertex-colored indexed cube meshes through the selected backend (`BLACK_ENGINE_BACKEND=d3d12|d3d11|d3d9|vulkan|opengl`), with **live scene mutation** (M moves an object, N adds/removes a third), free-fly camera, event-driven idle (zero busy-waiting), and resize handling. The same scene runs in a browser via separate WebGL 2 / WebGL 1 / WebGPU WASM builds. This remains a small prototype: no general scene graph, materials, non-indexed scene draw path, asset import, or shipped Black-Mesh/Black-Horizon system.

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

Current state, not the original plan:

1. **D3D12** — founding backend, migrated and Director-verified.
2. **RHI contract — v1.6**: the backend-agnostic device/encoder surface; every backend plugs into it, and unmigrated families report absence honestly.
3. **Vulkan 1.3, OpenGL 4.6, WebGL 2.0, WebGPU** — migrated and verified (browser families via WASM).
4. **Legacy long tail (contract v1.5)** — D3D11 fallback (FL 11_1→10_0), D3D9 Minimal, WebGL 1.0 Minimal shipped; their Director demo/browser passes remain open. D3D10-class hardware uses the D3D11 feature-level path.
5. **Still open**: OpenGL ES (Android device pending), older-version reduced paths for Vulkan/GL/GLES, broader hardware verification (AMD, Linux, GTX 1650), and GPU-timestamp measurements.
6. **After the backend campaign**: asset import, Black-Mesh spikes, and the MCP editor-control surface. The Director scheduled the full measured optimization pass last; Phase B (4.5/4.8/4.9, 4.1 reverted) has begun with before/after numbers.

Rule: each backend implements the same RHI contract or documents its feature tier honestly. Breadth never dilutes the contracts.

---

## THE BLACK SERIES TAXONOMY (the system family)

| Codename | Domain | Status |
|:---|:---|:---|
| **Black-Mesh (BM)** | Virtualized micro-mesh geometry, continuous cluster LOD — *our Nanite* | 🎯 Year 1 research crown; not shipped (Crown-tier prerequisites partially present on D3D12/Vulkan) |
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
- **Graphics backends** — five of six registered families now have implementations (eight backends total); OpenGL ES remains gated on an Android device.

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
