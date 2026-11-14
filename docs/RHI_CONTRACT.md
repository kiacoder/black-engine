# BLACK ENGINE — RHI CONTRACT
> **Status:** v1.5 — 2026-11-14 (changelog §12) · Contracts are the engine; subsystems are plug-ins to them.
> Implementation state: **Direct3D 12 and Vulkan are migrated** (backends #1/#2, demo user-verified on D3D12; Vulkan headless-verified). OpenGL migrated (backend #3, headless-verified). Capability registry CPU-tested (11/11 suites).

---

## 1. PURPOSE

The RHI (Render Hardware Interface) is the single backend-agnostic contract between Black Engine's renderer and every graphics API family. Its purpose is to make the Director's deployment floor — *"everything: Direct3D, Vulkan, OpenGL, OpenGL ES, WebGPU, all versions"* — achievable without diluting any backend's correctness.

Design stance: **the contract is data-first.** Capabilities are a registry, not a runtime negotiation. A backend never "self-reports" features; it implements a tier, and the tier's meaning is fixed here and tested in `rhi_capabilities_tests.cpp`.

## 2. NON-GOALS

- ❌ A lowest-common-denominator API: the contract exposes tiers honestly; modern backends are never constrained by the ancient tier.
- ❌ Speculative abstraction: no virtual method exists without a concrete consumer in the engine today. (Rule enforced by the Contract Owner.)
- ❌ Hiding the platform: backends may use every platform capability (Article Zero boundary), they just speak this contract outward.

## 3. API FAMILIES AND DEPLOYMENT PRIORITY

Director directive 2026-11-13. Metal dropped by the same directive.

| Priority | Family | Purpose | Highest tier |
|:---:|:---|:---|:---:|
| 1 | **Direct3D** | Windows (founding backend) | Crown (12) |
| 2 | **Vulkan** | Windows, Linux, Android | Crown (1.2+) |
| 3 | **OpenGL** | Older desktop hardware | Advanced (4.3+) |
| 4 | **OpenGL ES** | Older mobile hardware | Advanced (3.2) |
| 5 | **WebGPU** | Browser deployment | Modern |

## 4. CAPABILITY TIERS (normative)

| Tier | Name | Features (cumulative) | Realized by |
|:---:|:---|:---|:---|
| 1 | Minimal | indexed triangles, present | D3D9, GLES 2.0, GL ≤1.x |
| 2 | Classic | + instancing, multiple render targets | D3D10, GL 2.1–3.0 |
| 3 | Modern | + compute shaders, offscreen render chains | D3D11.0, GL 3.1–4.2, GLES 3.0/3.1, WebGPU |
| 4 | Advanced | + indirect draw, async compute, timeline fences | D3D11.1+, GL 4.3+, GLES 3.2 |
| 5 | Crown | + bindless resources, virtual/sparse memory | D3D12, Vulkan 1.2+ |

**Crown features are the prerequisite set for Black-Mesh (BM) and full Black-Horizon (BH).** Tier ≤ 4 backends run the engine with honestly reduced rendering paths (classic cascaded LODs, probe-based GI) — they never fake the crown systems. Version→tier mapping is normative in `engine/rhi/rhi_capabilities.cpp` and locked by tests.

## 5. RESOURCE MODEL

- **Handles are generation-checked** (`rhi::Handle`): a stale handle can never address a reused slot — same discipline as `black::Scene`.
- **Creation validates or fails.** Every create call returns a null handle plus a diagnostic string on failure. Backends never assert, never show dialogs (errors are data for `BlackEngine_Diagnose` and the MCP server).
- **Destruction is deferred and fence-safe by contract.** A destroyed resource lives until submitted GPU work that referenced it provably completed. The engine's `DeferredRetirement` policy is the reference implementation of the semantics; each backend implements the same guarantee (timeline fences natively on Tier 4+; emulated queues on lower tiers, reported honestly).
- **Memory residency** is explicit: `DeviceLocal` (default), `HostVisible` (upload/readback), `Sparse` (Tier 5 only — Black-Mesh page tables).
- **Formats validate per backend.** A backend that cannot represent a requested format rejects the request; it never silently substitutes.

## 6. SYNCHRONIZATION MODEL

- Every device exposes a **monotonically increasing fence value**: `Submit()` returns the value the work will signal; callers poll `CompletedValue()` or host-wait via `WaitForValue()`.
- **Tier 4+** maps this onto native timeline semaphores/fences. **Tier ≤ 3** emulates with an internal event queue and *reports the emulation* in diagnostics. This is the seam that lets the engine's non-blocking scene-update pipeline (already verified on D3D12) work identically on every backend.
- Swap chain: one swap chain per device in v1 (current engine scope); the frame-graph contract generalizes presentation later without breaking device code.

## 7. COMMAND ENCODING

- Tier 3+ records into native command lists. Tier 1–2 backends implement the same `IDevice` interface over immediate-mode calls and report their emulation tier honestly. The engine's draw loop (record → submit → present → signal) is identical on every tier; only the encoder's internals differ.

## 8. FRAME GRAPH (data, not code — per the Master Plan)

Passes *declare* resource usage (reads/writes); the scheduler resolves barriers, aliases, and render-pass merges. The RHI contract supplies the vocabulary (`BufferUsage`, `TextureUsage`, residency) and the fence semantics the scheduler plans against. The frame-graph contract document is a Phase 1.0 deliverable and will amend, not break, this document.

## 9. SHADER STRATEGY (open questions — tracked, not hidden)

Article Zero forbids third-party runtime code, so shader ingestion is a real research question per backend:

| Backend | v1 approach | Open question |
|---|---|---|
| Direct3D | OS `d3dcompiler_47.dll` (already shipped by Windows; **zero bytes shipped by us**) — verified in the prototype | — |
| Vulkan | needs SPIR-V: own first-party translator vs. text GLSL→SPIR-V pipeline — **unresolved** | Can a minimal HLSL-subset→SPIR-V translator live inside Article Zero? |
| OpenGL | GLSL source strings | Version-specific dialect per tier |
| OpenGL ES | GLSL ES source | Precision qualifiers per tier |
| WebGPU | WGSL or SPIR-V module; the *browser* is the platform boundary (Article Zero compliant) | Emscripten-class toolchain: toolchain ok, runtime parts are an Article Zero review item |

Permutation budget stays tiny by design (afternoon pillar): fewer shader permutations than any competitor, precached on background pipes.

## 10. MIGRATION PLAN (one verified increment per backend)

| Step | Work | Gate |
|:---:|:---|:---|
| 1 | **D3D12 re-home**: move the verified renderer's device/queue/fence/swap-chain/pipeline/upload behind `IDevice`; app behavior bit-identical | user visual re-verification + 8/8+ tests |
| 2 | **Vulkan backend**: device/swapchain/pipeline/encoder over Vulkan 1.2+; targets Linux same session if driver available | renders the same demo on RTX 4060 + any Linux box we can reach |
| 3 | **OpenGL 4.6 backend**: encoder-over-immediate | same demo, same title diagnostics |
| 4 | **GLES 3.2 / WebGPU**: emulated/mobile paths; WebGPU needs the browser-host decision | demo per platform |
| 5 | **Ancient tiers (D3D9/10, GL 2.1, GLES 2.0)**: reduced-path renderer tier | honest capability table in `BlackEngine_Diagnose` |

Each step lands as its own commit with benchmarks and a verification-table row. Hardware gates are real: Metal was dropped; Android/iOS-class verification needs devices; the browser tier needs the hosting decision.

## 11. CONTRACT CHANGE RULES

1. Only the Contract Owner amends this document; backends never widen it unilaterally.
2. Every amendment updates `rhi_capabilities_tests.cpp` in the same commit.
3. The public RHI surface only ever shrinks or stays flat unless the Director approves growth (Pillar 4).
4. When in doubt: Article Zero, the honesty rule, and the tiers decide.

## 12. CHANGELOG



### v1.5 (2026-11-14 — the legacy long tail)
- **Direct3D 11 backend (the fallback tier)**: generation {11,0} selected
  explicitly via `DeviceDesc::direct3DGeneration` (`BLACK_ENGINE_BACKEND=d3d11`);
  feature-level cascade 11_1 → 10_0 with tier honesty (11_1+ Advanced, 11_0
  Modern, 10_x Classic); push constants map to a dynamic constant buffer
  (Map/WRITE_DISCARD); event-free immediate-mode submission reported honestly;
  legacy DISCARD swap chain (FLIP upgrade deferred to the optimization
  rewrite — D3D11CreateDeviceAndSwapChain rejects FLIP effects with
  E_INVALIDARG, and factory-created FLIP chains reject GetBuffer(0) with
  DXGI_ERROR_INVALID_CALL before first present; both evidenced during
  bring-up). D3D10 hardware is served by D3D11 at FL 10_x (no standalone
  D3D10 runtime ships on modern Windows).
- **Direct3D 9 backend (the ancient Minimal tier)**: generation {9,0};
  `DrawIndexedPrimitiveUP` user-pointer draws; 16-bit indices only (R32_UINT
  converts at creation, values > 65535 refused with LastError); the 64-byte
  block feeds SetVertexShaderConstantF; SM 3.0 with SM 2.0 fallback via the
  OS d3dcompiler; Depth32_Float requests served by the device's auto-depth
  D24S8 (D3D9 has no float depth — substitution documented in the backend
  header, never claimed); pixel-verified on the Intel UHD.
- **WebGL 1.0 backend (Minimal tier)**: generation {1,0} of the WebGL family;
  ESSL 100 canonical shaders (`glsl-es-100` row in the renderer), no VAO, no
  UBO (per-draw uniform matrix), 16-bit indices converted at creation,
  `glFinish` binary-fence emulation reported honestly. Pixel-verified via the
  CDP driver (`tools/browser/verify_webgl1.mjs`); Director browser pass is
  the remaining gate.
- All three: minimal honest reduced paths — the registry's tier table is now
  verified reality for every registered family.
- `IDevice::ReadSwapChainPixels` added: per-region host readback of the swap
  chain image (8-bit RGBA, top-left origin). Consumers: the native test
  suites' pixel assertions (§2 verification hardening). WebGL/WebGPU refuse
  honestly (browser-hosted verification reads through the harness).
- `DeviceDesc.gpuHint` added: "igpu"/"intel"/"nvidia"/"amd"/"index:N" — a
  backend that cannot honor the hint fails with LastError, never silently
  uses another GPU (the potato-tier verification depends on this honesty).
  WGL cannot select adapters; the OpenGL backend captures GL_RENDERER into
  AdapterName instead and refuses hints honestly.

- **v1.3 (2026-11-13, OpenGL backend migration + WebGL family).**
  - Added the **WebGL** family (priority 6): WebGL 2.0 = Classic tier (GLES 3.0-class features minus compute — WebGL has no compute shaders), WebGL 1.0 = Minimal. Honest tier note: no compute ever in WebGL.
  - Tier model correction: `OffscreenRenderChains` moved from Modern to Classic (MRT/FBO-era capability; WebGL 2.0 and D3D10-class hardware have it, none have compute).
  - **OpenGL backend migrated** (`engine/rhi/rhi_opengl.cpp`): first-party WGL/GL declarations, GL 4.6 core context via WGL_ARB_create_context (3.3 fallback, legacy-1.1 honest floor), GLSL ingested as source compiled by the **driver** (the GL compiler is the platform compiler — same boundary as d3dcompiler), default-framebuffer rendering, UBO push-constant emulation (64-byte block, binding 0), depth from the pixel format. Capability tier reported honestly per the actual context created (Advanced on 4.3+).

- **v1.2 (2026-11-13, Vulkan backend migration).**
  - Added `IDevice::ShaderLanguage()` ("hlsl", "glsl", ...) — the renderer keeps one canonical source per language and supplies the matching variant.
  - **Vulkan backend migrated** (`engine/rhi/rhi_vulkan.cpp`): Vulkan 1.3 dynamic rendering (no legacy render passes), loader loaded dynamically (`vulkan-1.dll` — platform component), two frames in flight, fence-tagged deferred retirement inside the backend.
  - **Shader strategy for Vulkan resolved (§9):** GLSL sources compile to SPIR-V at BUILD time via `glslc` (from the Android NDK toolchain — a build tool, same constitutional category as the C++ compiler; nothing third-party ships or runs inside the engine). `CreateShader` matches the canonical source by exact content and serves the compiled module; other sources are rejected honestly. The Khronos loader-ABI header (`vulkan_core.h`) is a platform header, staged into the build dir (never the repo).
  - Win32-surface ABI subset declared first-party (values are frozen Vulkan ABI).
- **v1.1 (2026-11-13, during the D3D12 re-home).** Gaps found by auditing the frozen v1.0 against the verified renderer — not by speculation:
  - Added shader ingestion: `ShaderHandle`, `ShaderStage`, `IDevice::CreateShader` (engine ships source in its canonical language; Direct3D ingests via the OS compiler — zero bytes shipped by us).
  - `PipelineDesc` now references `ShaderHandle`s (raw blob pointers removed).
  - Added the command-encoder surface: `BeginRenderPass`/`EndRenderPass`, `SetViewport`, `SetPipeline`, `SetPushConstants` (one 64-byte block — the verified demo's exact surface), `BindVertexBuffer`, `BindIndexBuffer` (R32_UINT), `DrawIndexed`.
  - Added `BufferDesc::initialData` (host-visible upload path, the verified renderer's upload-heap semantics).
  - Added `IDevice::AdapterName()` for diagnostics surfaces.
  - v1 scope documented honestly: upload-heap buffers only, single depth-stencil texture, single swap chain per device, fixed vertex layout and root-constant block. All generalizations are explicit future amendments.
- **v1.0 (2026-11-13).** Initial freeze: families, tiers, resource model, sync model, factory honesty.

---
*Frozen 2026-11-13 by the Contract Owner under Director Kiacoder. Files: `engine/rhi/rhi_types.h` (types) · `engine/rhi/rhi_capabilities.{h,cpp}` (registry) · `engine/rhi/rhi_device.{h,cpp}` (device contract + factory) · `engine/rhi/rhi_d3d12.{h,cpp}` (backend #1) · `tests/rhi_capabilities_tests.cpp` + `tests/rhi_d3d12_tests.cpp` (locks).*
