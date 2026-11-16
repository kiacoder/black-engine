# ⬛ BLACK ENGINE — MASTER PLAN
> Constitution and long-range strategy for researching an open-source engine with virtualized geometry and dynamic global illumination; these rendering systems remain roadmap goals, not shipped features.
> Zero third-party runtime dependencies. Potato-first is a target, not a verified low-end performance claim. Learnable in an afternoon. Open to the last byte.
>
> **Director:** Kiacoder (Kiarash Zare) · **Builder fleet:** ZCode agent fleet
> **Status:** Constitution ratified 2026-11-07 · **Home:** `C:\Users\kiacoder\black-engine\`  
> **Current status:** [docs/CURRENT_STATUS.md](CURRENT_STATUS.md) · [active tasks and measurements](BACKEND_OPEN_TASKS.md)

---

## ARTICLE ZERO — THE DEPENDENCY RULE

**Black Engine contains no third-party code. Ever.**

- The dependency graph has exactly **one node**: the engine itself.
- The only permitted externals are the **platform**: Windows OS APIs, D3D12/Vulkan, the GPU driver, and the OS-provided shader compiler (`d3dcompiler_47.dll` — already on every Windows machine, we ship nothing).
- Everything between the OS and the pixels is **Black-native**: math, memory, mesh processing, asset formats, compression, audio, UI data structures.
- Every file in the repo is either written by the Black fleet or it does not get merged. No exceptions, no "just for now."
- Consequence: megabyte-scale binaries, instant startup, no CVE treadmill, no license headers, no supply chain to audit — **because the supply chain is the fleet.**

---

## THE FIVE PILLARS

### 1. Invented, not assembled
We do not clone Nanite or Lumen. We build **original technology** and publish it. When real-time graphics is discussed in 2030, Black papers get cited. Ideas may be studied from public sources (UE source is viewable — studying ideas is legal; taking one line of code is forbidden and will never happen under Article Zero anyway).

### 2. Potato-first
The **default optimization target** is the 4GB VRAM / integrated GPU / low-TDP laptop tier (reference machine: GTX 1650 / ThinkBook 16p), grading *up* to high-end. Epic optimizes for the 4090 and degrades down; we optimize the other direction. Nobody else in the industry does this. Low-end capability is a first-class feature, tested per release on the reference tier.

### 3. Lighter than the lightest
The engine feels like the Blackout Kit daemon: small, sharp, supervised. Target envelope for the full rendering core: **< 5 MB compiled**, **< 100 ms cold init**, RAM/VRAM usage reported and budgeted per subsystem, every allocation owned by a Black allocator.

### 4. Learnable in an afternoon
If a concept needs a tutorial video, the API failed. Rules:
- Count nothing, hide nothing, name things clearly.
- One obvious way to do each thing.
- Sensible defaults that produce something beautiful with zero configuration.
- API surface measured per release: **the number of public entry points only ever shrinks or stays flat unless the Director approves growth.**

### 5. Open to the last byte
MIT license. All of it — engine, inventions, tooling, formats. The moat is not secrecy; the moat is being **first + smallest + easiest + lowest-end-capable simultaneously.**

---

## THE META-STANDARD: BUILT THE KIACODER WAY

Inherited from the verified discipline of Blackout Kit and Blackout Kit Mobile (audited 2026-11-07):

- **Refuse, don't fake.** An unimplemented feature reports its absence. A number we cannot measure is not displayed. The speed-test incident (fake number derived from a config hash → feature *removed rather than faked*) is the founding precedent.
- **Verified, not promised.** Every public claim in docs ships with a measurement. A README table that says "Verified on: [hardware, date, numbers]" or the claim comes out.
- **War-story comments.** Every non-obvious constant and every defensive pattern carries the *failure that motivated it*, not a description of the code.
- **Contracts first.** Subsystem boundaries are written as ABI/format contracts *before* subsystems are built. The contracts are the engine; the subsystems are plug-ins to them.
- **Hardware verification is separate from implementation.** "Implemented" means code exists. "Verified" means it ran end-to-end on the reference machine. The two words are never conflated, in code or in docs.
- **No stranded partial capabilities.** We do not implement one visible slice of a subsystem, call the task done, and abandon the rest. A spike or milestone may be intentionally narrow, but it must name the complete capability it advances, record its limits, and remain on the active roadmap until the integrated end-to-end capability is finished. Completion requires production-path integration, correctness and failure-path tests, reference-hardware verification, performance/memory measurements, diagnostics/tooling, and accurate documentation. The goal is not merely "works"; it is exceptional quality within the project's constraints.

---

## SYSTEM TAXONOMY (Black Series canonical)

| Abbrev | Codename | Domain | Status |
|:---:|:---|:---|:---|
| **BM** | Black-Mesh | Complete virtualized micro-mesh geometry system: clustering, hierarchy, GPU visibility/rasterization, continuous LOD, occlusion, streaming/residency, materials, and tooling (our Nanite-equivalent crown system) | 🎯 Year 1 crown / Phase 1 target |
| **BH** | Black-Horizon | Dynamic real-time global illumination (our Lumen) | Phase 2 |
| **BU** | Black-Upscale | Native temporal upscaler (our DLSS/FSR replacement) + universal upscaler substrate (jitter, motion vectors, variance-clipped history) shared with BM's subpixel LOD hiding | Phase 2, substrate in Phase 1 |
| **BR** | Black-Rupture | Physics: stress solver, fracture, collision | Future |
| **BX** | Black-Matter | GPU particles & volumetric VFX | Future |
| **BT** | Black-Track | Neural face tracking / visemes | Lives in Blackstream |
| **BE** | Black-Echo | Neural TTS | Lives in Blackstream |
| **BMD** | Black-Mind | Autonomous co-host cognition | Lives in Blackstream |
| **BC** | Black-Canvas | Broadcast compositor | Lives in Blackstream |

> Naming rule: **BE** = Black *Engine* (the foundation), **BS** = Blackstream (the studio app), **BK** = Blackout Kit. Products and branches are never conflated.

---

## SUBSYSTEM RESEARCH DOCTRINE

**We do not follow Epic. Every subsystem is an open research question.**

Epic's choices are 30 years of accumulated constraints (backward compatibility, editor legacy, PS4-era targets). For each engine part, the loop is:

1. **Read** — study public technical documentation and permitted source-level behavior across Unreal, Unity, Godot, and relevant graphics research; source inspection is for understanding architecture only, never copying code (Article Zero).
2. **Question** — ask "what did they *not* try? what constraint are they obeying that we aren't?"
3. **Spike** — test the alternative with a measurable prototype in `research/`
The first cross-engine synthesis is [Competitor Intelligence — Unreal, Unity, and Godot](../research/19-competitor-cheat-codes-unity-godot-unreal.md). Its proposals are research priorities, not implementation claims; adopt them only through contracts, measured spikes, and the verification standard.
4. **Verdict** — adopt only what the numbers prove; write the spike report either way

Prior art already banked (2026-10-17 research, `memory/projects/black-series/`): wavefront-aggregated atomics (`WaveOpUtil.ush`), Surrogate Components + async PSO precaching (FastGeoStreaming), lock-free async message store, UE 5.7/5.8/6 feature audits, Unity 6 benchmark.

### Per-subsystem open questions

| Subsystem | Epic's way | Our open question (candidate better ways) |
|---|---|---|
| **3D Mesh (BM)** | Nanite: triangle clusters → DAG, software raster visibility buffer | Can we go *beyond* triangles — quadric/implicit field clusters, wave-aggregated raster atomics (−97% contention, from `WaveOpUtil.ush` study)? |
| **Textures / Materials** | Virtual texturing, BC7, material graphs | Continuous neural fields for extreme cases? Own micro-codec? Material model simple enough for the "afternoon" pillar |
| **Lighting / GI (BH)** | Lumen: SDF tracing + surface cache + probe hierarchy | Lumen Probes (5.8) target low-end — can probe occlusion be replaced with something analytic? Final-gather caching tricks Epic abandoned? |
| **Shadows** | Virtual shadow maps per-light | One shadow structure for ALL light types? SDF soft shadows merged with BH's structure (share the data — zero extra cost) |
| **Physics (BR)** | Chaos: rigid bodies, destruction | Stress-solver-first fracture (breaks where forces actually go), deterministic replay, GPU-only path? |
| **Audio / SFX** | Audio mixer, DSP graph, convolution reverb | SIMD/wave-summed mixing (Epic's own trick, applied to audio), per-listener spatial solve, zero-copy from BMD/TTS |
| **Particles (BX)** | Niagara: event-driven GPU sim | Fixed-function "energy archetypes" instead of graph complexity? 1M particles on integrated GPUs (potato-first) |
| **AI (in-engine)** | Behavior trees, EQS, Mass AI | LLM-affective driven agents (NKI), autonomic nervous system model — invented tech, no Epic equivalent |
| **Animation** | Control Rig, IK chains, blend trees | IK as optimization on a physical pendulum model? Muscle-strain tensors instead of keyframe stacks |
| **Terrain** | 5.8 Mesh Terrain (Nanite sculpt) | Mesh terrain is brand-new to Epic — we can design BM-native terrain from day one, no heightmap legacy to carry |
| **Asset pipeline** | uAsset binary +cook step | Live-loadable `.bsx` format: no cook, no editor round-trip, streaming-friendly, text-diffable where possible |
| **Frame orchestration** | Task graph + tick groups | Frame graph as *data* (passes declare, scheduler resolves) + async PSO precache pattern from FastGeoStreaming study |
| **Shader compile** | Offline DDC, thousands of permutations | Few permutations by design (afternoon pillar), OS d3dcompiler, precache on background pipes — zero stutter budget |
| **Networking** | Iris replication (UE6 direction) | Out of scope Year 1; revisit for WormholeSync era |

Rule: this table is a living document. Every spike that answers a question updates it with the measured verdict — including verdicts that say *"Epic's way wins."* We are not contrarian for its own sake; we are **open** where Epic is constrained.

---

## GRAPHICS API STRATEGY

> Director directives, 2026-11-13: **the API support floor is "everything."** Metal is dropped. The table below is the deployment strategy; current implementation and verification state is summarized in [`CURRENT_STATUS.md`](CURRENT_STATUS.md) and [`BACKEND_OPEN_TASKS.md`](BACKEND_OPEN_TASKS.md).

| Priority | Family | Purpose |
|:---:|:---|:---|
| 1 | **Direct3D** | Windows (founding backend) — ✅ D3D12/11/9 implementations; D3D12 user-verified, D3D11/D3D9 Director demo passes pending |
| 2 | **Vulkan** | Windows, Linux, Android — ✅ migrated, user-verified |
| 3 | **OpenGL** | Older desktop hardware — ✅ migrated, user-verified |
| 4 | **OpenGL ES** | Older mobile hardware — unmigrated |
| 5 | **WebGPU** | Browser deployment — ✅ migrated (WASM target); CDP pixel verification + Director browser pass recorded |
| 6 | **WebGL** | Browser deployment (legacy) — ✅ WebGL 2.0 and 1.0 migrated (WASM targets; WebGL 1.0 Director pass pending) |

**The RHI contract is v2.1 (2026-11-16; adds compute/storage buffers, explicit buffer transitions/copies/readback, and fixed-count indexed-indirect execution on D3D12/Vulkan)** — see [`RHI_CONTRACT.md`](RHI_CONTRACT.md) and `engine/rhi/`. Capability tiers are normative; backend implementation and verification vary by API/version. Current implementations include D3D12, D3D11, D3D9, Vulkan, OpenGL, WebGL 2/1, and WebGPU; OpenGL ES remains unmigrated. Older-version reduced paths remain open. Tier labels describe contract targets and must not be read as proof every mapped version is implemented or hardware-verified. Backends report limitations honestly (Refuse-don't-fake applies to capability claims).

---

## YEARS ROADMAP

> Granularity rule: only the current phase is detailed to tasks. Later phases stay high-level and get re-planned with what we learned.

### YEAR 1 — Foundation & Black-Mesh (the crown)

**Black-Mesh product contract:** Black-Mesh is the engine's Nanite-equivalent virtualized geometry system—not a culling feature or a finite research spike. Its complete scope and non-negotiable completion gates are defined in [`research/BLACK_MESH_VISION.md`](../research/BLACK_MESH_VISION.md). Phase 1.1 spikes are staged engineering milestones toward that integrated product; the ≥10M-triangle demonstration is a minimum exit proof, not the system's ultimate scope. A capability is not complete until integrated, correctness-verified, measured, tooled, and documented end-to-end.

**Phase 1.0 — Engine skeleton & architectural speed foundations (weeks, not months)**
- [x] Repo structure: `engine/` (C++23 core) · `docs/` · `research/` (spike reports & benchmarks) · `tools/` (build & verification scripts)
- [x] Build system: CMake, C++23, single static core + thin DLL export layer; build time tracked as a metric (`4.7`)
- [x] `BlackMath`: vectors/matrices/quats/SIMD — no DirectXMath (Article Zero)
- [ ] D3D12 device layer + frame graph (CPU compiler v0.3; D3D12/Vulkan native transitions, compiled-pass executor, physical placed-resource/shared-memory aliasing, offscreen scene/copy-composite, and fence-aware 3-slot transient ring implemented and hardware-tested; sampled post-process/material sampling and broader multi-resource production use remain open — see FRAME_GRAPH_CONTRACT.md)
- [ ] Allocator & memory pressure suite (`4.6`, `4.6a`, `4.6b`): per-frame linear bump arena, `VirtualAlloc` reserve/commit pools, all VRAM/CPU allocations flow through Black allocators, and DXGI `RegisterVideoMemoryBudgetChangeNotificationEvent` listener for 4 GB VRAM safety
- [ ] Sub-100 ms cold boot & zero-parse pipeline (`4.10`–`4.12`): zero static C++ constructors before `main()`, `/LTCG /OPT:REF /OPT:ICF`, `/DELAYLOAD` RHI backends overlapped with Win32 `HWND` creation, disk-serialized binary PSO cache (`ID3D12PipelineLibrary` / `VkPipelineCache`), and memory-mapped `.bsx` structs (`MapViewOfFile` + `PrefetchVirtualMemory`)
- [ ] Draw & scene fast-path foundation (`4.13`–`4.18`): auto-instancing / `ExecuteIndirect` batching, Tier 5 bindless descriptor indexing, SoA `Scene` arrays without per-frame `shared_ptr` ref-counting, dirty-bitset $O(\text{dirty})$ transform refresh, quantized 16-bit/10-10-10-2 vertex formats, and Early-Z front-to-back opaque sorting
- [ ] `BlackEngine_Diagnose()`: the "blackout doctor" of the engine — dumps device caps, budgets, timings, verification state

**Phase 1.1 — Black-Mesh architecture and GPU pipeline milestones (the science toward the crown)**
One spike = one question answered by measurement, written up in `research/`. Proposed order:
- [x] Spike A — Cluster builder: deterministic Morton/source-order partitioning, local 16-bit indices, conservative bounds, zero lossless error, CPU + payload-memory A/B; visualizer and GPU use remain open ([research report](../research/black-mesh-spike-a-cluster-builder.md))
- [x] Spike B — Bottom-up cluster hierarchy: deterministic tree-shaped DAG over immutable Spike-A leaves; exact union AABBs, outward-rounded conservative spheres, child-sphere reach separated from inherited geometric error; fanout 2/3/4/8/16 CPU + metadata A/B. The 2026-11-16 audit hardens failed-build publication to preserve prior output and refreshes the Release benchmark to 45 measured observations per fanout with logical-size and vector-capacity memory accounting. Full Debug and Release builds pass. Latest full CTest has 37 registered / 36 enabled tests: all 36 enabled tests pass, and the documented Intel Vulkan-iGPU test remains disabled. The D3D12/Vulkan renderer now packs hierarchy nodes root-to-leaf and performs level-synchronous top-down visibility propagation; compacted visible-frontier scheduling, shared-child DAG deduplication, simplification, and GPU visible-ID/count-buffer indirect remain open ([research report](../research/black-mesh-spike-b-cluster-hierarchy.md), [GPU renderer report](../research/black-mesh-spike-d-gpu-driven-culling.md))
- [x] Spike C — GPU cluster culling + indirect draw: RHI v2.1 compute/storage/buffer-transition/readback/indirect APIs and native D3D12/Vulkan dispatch are implemented; the renderer packs hierarchy nodes root-to-leaf, dispatches one visibility kernel per depth, then runs a leaf kernel that writes one 20-byte command per cluster; renderer executes one indexed-indirect draw. CPU flat/hierarchy visible sets must agree exactly; GPU readback enforces no false negatives while allowing conservative extra visible clusters under the wider float32 margin. Repeated-frame reuse, transform rebuild, stress fixture, and presented pixels pass on RTX 4060. Release fanout 2→16 GPU-compute p50 moved 32.768→12.288 µs on D3D12 and 35.968→15.808 µs on Vulkan; whole-command-list p50 moved 76.800→57.344 µs and 89.664→69.888 µs. These are absolute costs, not a speedup: no direct/no-culling baseline or VRAM delta was measured. This campaign was called “GPU Spike D” in the working handoff. Compacted visible-frontier scheduling and visible-ID/count-buffer, depth-pyramid occlusion, buffer-aware FrameGraph, multi-material/multi-mesh metadata, broader workloads, and actual VRAM measurement remain open ([CPU reference](../research/black-mesh-spike-c-culling.md), [GPU implementation](../research/black-mesh-spike-d-gpu-driven-culling.md))
- [x] CPU continuous-LOD foundation — deterministic QEM simplification, conservative mesh-to-mesh error bounds, parent representations, projected-error/hysteresis selector, topology-aware spatial parent groups, and a recursively merged spatial LOD hierarchy. Verified CPU fixture: 256 → 144 → 86 triangles, 8 spatial groups → one root group, cumulative conservative error 2.90139 mesh-space units. This is bounded offline preprocessing, not runtime LOD; recursive merged levels now use bounded edge-connected clusters; base source ingestion still uses Morton clusters and rejects disconnected groups until connected base-cluster balancing is proven. See [continuous LOD research](../research/20-black-mesh-continuous-lod.md) and [recursive spatial handoff](HANDOFF-2026-11-16-black-mesh-recursive-spatial-lod.md).
- [x] Mixed-LOD boundary-stitching primitive and spatial neighbor graph ? detect T-junctions, insert missing collinear boundary vertices, and re-triangulate a coarse-side seam; derive actual neighboring parent groups from source-edge/cluster ownership; validate a generated simplified parent against an adjacent source-resolution patch, including reverse-order stitching and transactional graph validation. Focused Debug/Release tests pass. This remains CPU preprocessing/validation, not runtime selection ([neighbor graph handoff](HANDOFF-2026-11-16-black-mesh-spatial-lod-neighbors.md)).
- [ ] Integrated mixed-LOD neighbor transitions — map actual adjacent hierarchy regions, handle curved/non-coplanar boundaries, prove crack-free stitching/morphing, and validate camera-driven refinement/coarsening on real assets.
- [x] Connected-cluster primitive for recursive merged levels ? deterministic bounded edge-connected clusters, non-manifold rejection, exact coverage, and transactional output; used at every recursive merged LOD level and verified in Debug/Release.
- [ ] Complete connected-cluster ingestion ? replace the base Morton path only after tail-cluster rebalancing and compactness-aware group growth prevent tiny/skinny unsimplifiable regions; validate arbitrary production meshes and large-scale preprocessing.
- [x] Recursive spatial parent/child region links ? exact original-triangle ancestry maps each fine spatial group to exactly one next-level parent; split/non-nested regions reject transactionally; Debug/Release tests cover the 8-group ? 1-root fixture.
- [x] CPU mixed-LOD frontier reference ? ancestry-derived group links, projected-error/hysteresis selection, exact source coverage, 2:1 neighbor balancing, seam reporting, transactional seam application, and a merged Scene MeshData payload that passes BuildClusters + BuildClusterHierarchy; Debug/Release focused tests pass.
- [x] D3D12 renderer vertical slice ? CPU-selected/stiched/merged LOD frontier is accepted by Scene and rendered through GPU cluster culling + indirect draw; CPU oracle passes in Debug and Release.
- [ ] GPU runtime frontier + production LOD payloads ? GPU-resident traversal/compaction, indirect renderer submission, streaming, curved-boundary transitions, normals/tangents/UV/material/skinning/deformation, and large-asset validation.
 — normals/tangents/UV/material/skinning/deformation preservation, transform-aware world-space error, camera-driven hierarchy traversal and renderer integration.
- [ ] Spike D — Visibility buffer + deferred material resolve: the software-raster core question, on-cluster triangles
- [ ] Spike E — Virtual memory paging: cluster residency in a virtual address space, page-in cost measured
- Gate for Phase 1.1 exit: a demo scene of ≥ 10M triangles rendered with zero manual LODs, stable frame time on the reference tier, all five spike reports written.

**Phase 1.2 — BM integration**
- [ ] Mesh import (own `.bsx` Black-native container), clusterizer behind it
- [ ] Streaming: background cluster paging with VRAM budget
- [ ] LOD visualization modes (cluster debug view — make the tech *seeable*, this doubles as marketing)
- [ ] ⛳ **THE FIRST "HOLY CRAP" DEMO** — this is the public-launch asset. Screenshot-able, recordable, undeniable.

### YEAR 2 — Black-Horizon (the second crown)
> Phase 2 also births **BU (Black-Upscale)**: the universal upscaler substrate (Halton jitter, unjittered motion vectors, variance-clipped history, mip bias) is built alongside Phase 1's renderer — BM needs it for subpixel-LOD hiding — and Phase 2 ships the self-developed temporal upscaler on top of it. DLSS/FSR remain excluded by Article Zero (fenced optional plug-ins only if the Director ever grants an exception). Armilary evolution path: Neural-Chrono Warp.
- SDF scene representation built from BM clusters (the two systems must share structures — contracts decided in Phase 1.0)
- SDF tracing: soft shadows, AO, single-bounce diffuse gather
- Surface-cache radiance atlas for multi-bounce; probe fallback tier for integrated GPUs
- Specular reflections screen-space → SDF fallback chain
- ⛳ Demo: fully dynamic lighting, no lightmaps, stable on GTX 1650 tier

### YEAR 3 — BR + BX + the ecosystem
- Black-Rupture physics (stress/fracture solver — deterministic, multithreaded)
- Black-Matter VFX
- Tooling: asset CLI, hot-reload, the "afternoon learning curve" API polish pass
- **Future task — Black Engine MCP server:** give AI agents full access to control and interact with the editor. **Everything in the editor must be accessible through MCP**, including inspecting and changing scenes, objects, assets, materials, lighting, camera, editor state, running and testing experiences, and reading diagnostics. Every new editor capability must have a corresponding MCP-accessible operation or resource; do not design AI access as an afterthought. Define the complete capability contract, permissions/confirmation for destructive or external actions, error reporting, and verification before implementation. This is a future requirement, not an implemented feature; design the server consistently with Article Zero and the platform boundary.
- Public launch strategy executes (below)

### BEYOND — The Armilary toys
ChronoGhost, NeuralCrowd, WormholeSync, AegisBond, NeuroDirector, Neuro-Surface VTX, Collapse-GI, Neuro-Kinematic Instinct, Neural-Chrono Warp — each becomes a standalone research demo when the foundation can carry it. These are the papers that make history.

---

## ORG: THE AGENT FLEET

| Role | Owner | Scope |
|---|---|---|
| **Director** | Kiacoder | Vision, taste, demo reviews, priority calls, "this feels wrong" veto. Full-time job — the scarcest resource |
| **Contract Owner** | Lead session (this agent) | Owns all ABI/format/frame-graph contracts; arbitrates collisions between parallel agents; merges to main |
| **BM Agent** | Parallel agent | Phases 1.1–1.2 spikes & integration, inside the BM contract |
| **BH Agent** | Parallel agent (starts Year 2, or early if BM contracts freeze) | Horizon spikes |
| **Verification Agent** | Parallel agent | Benchmarks, `BlackEngine_Diagnose` reports, claim-testing — runs against every merge |

**Fleet rules:**
1. Agents never edit outside their contract boundary; contract changes go through the Contract Owner.
2. Every agent merge ships with benchmarks + a verification table row.
3. Small verified increments. A huge unverified batch is a rejection, not a merge.
4. Spike work writes a *report* (question, method, measurement, verdict), not just code.

---

## VERIFICATION STANDARD (every phase)

- Reference tier: ThinkBook 16p (RTX, 4GB VRAM class) — every milestone verified there first
- Stretch tier: GTX 1650 / integrated — potato-first proof
- Metrics tracked per commit: frame time (p50/p99), VRAM, RAM, binary size, cold init, build time, API surface count
- Every public-facing number in docs must reproduce via `BlackEngine_Diagnose` output or the claim comes out (Refuse-don't-fake applies to ourselves)
- Before any major implementation: challenge assumptions — identity, licensing, format, and whether it was *measured* or merely *believed*

---

## OPEN-SOURCE LAUNCH STRATEGY

- **Private until the Phase 1.2 demo.** Hype with evidence beats hype with promises. The repo goes public with a working ≥10M-triangle demo, spike reports, and benchmark tables — not with a skeleton.
- Name & identity: "Black Engine" is the codename; the public launch deserves its own brand decision (Director's call, closer to launch).
- License: MIT, from the first public commit.
- Positioning sentence (final form): **"The first truly open-source engine with virtualized geometry and dynamic global illumination."** Unreal is source-available, not open. Godot is open but has neither system (proposal #2793 open since 2021). The intersection is empty. We fill it.
- Built the unprecedented way, stated openly: *the first AAA-class engine built by an AI fleet under one human director.* That's not a secret to hide — it's a second first.

---

## NON-GOALS (protected by this constitution)

- ❌ Overtaking UE/Godot in general adoption this decade. We take the crown (tech), dominate the niche (VTubing/streaming via Blackstream), and let the flywheel turn.
- ❌ Third-party middleware, ever (Article Zero).
- ❌ Feature growth beyond contracts before the current crown is verified.
- ❌ Claiming anything is "production-ready" based on a viewer render alone.

*This document is the constitution. When in doubt, the Article, the Pillars, and the Standard decide.*
