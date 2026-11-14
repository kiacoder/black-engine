# BLACK ENGINE — RHI CONTRACT
> **Status:** v1.7 — 2026-11-14 (changelog §12) · Contracts are the engine; subsystems are plug-ins to them.
> Current implementation summary: native backends include D3D12, D3D11, D3D9, Vulkan, and OpenGL; browser/WASM backends include WebGL 2, WebGL 1, and WebGPU. OpenGL ES remains unmigrated. Backend tier claims are contract mappings; verification coverage and known exceptions are tracked in [`CURRENT_STATUS.md`](CURRENT_STATUS.md) and [`BACKEND_OPEN_TASKS.md`](BACKEND_OPEN_TASKS.md). The current CTest snapshot (Debug and Release, 2026-11-14) is 18 registered: 17 enabled passed, one Vulkan-iGPU test disabled.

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
| 6 | **WebGL** | Browser deployment (legacy) | Classic (2.0), Minimal (1.0) |

## 4. CAPABILITY TIERS (normative)

| Tier | Name | Features (cumulative) | Realized by |
|:---:|:---|:---|:---|
| 1 | Minimal | indexed triangles, present | D3D9, WebGL 1.0; GLES 2.0/GL ≤1.x are target mappings, not implemented backends |
| 2 | Classic | + instancing, multiple render targets | D3D10-class via D3D11 FL 10_x, GL 2.1–3.0; WebGL 2.0 has browser-specific restrictions |
| 3 | Modern | + compute shaders, offscreen render chains | D3D11.0, GL 3.1–4.2, WebGPU; GLES 3.0/3.1 target mapping |
| 4 | Advanced | + indirect draw, async compute, timeline fences | D3D11.1+, GL 4.3+; GLES 3.2 target mapping |
| 5 | Crown | + bindless resources, virtual/sparse memory | D3D12, Vulkan 1.2+ |

**Crown features are the prerequisite set for Black-Mesh (BM) and full Black-Horizon (BH).** Tier ≤ 4 backends run the engine with honestly reduced rendering paths (classic cascaded LODs, probe-based GI) — they never fake the crown systems. Version→tier mapping is normative in `engine/rhi/rhi_capabilities.cpp` and locked by tests.

## 5. RESOURCE MODEL

- **Handles are generation-checked** (`rhi::Handle`): a stale handle can never address a reused slot — same discipline as `black::Scene`.
- **Creation validates or fails.** Every create call returns a null handle plus a diagnostic string on failure. Backends never assert, never show dialogs (errors are data for `BlackEngine_Diagnose` and the MCP server).
- **Destruction is required to respect in-flight GPU use; implementation mechanism varies by backend.** D3D12/Vulkan use fence-tagged retirement for supported resources. Immediate-mode, CPU-backed, and browser paths may use different documented completion/lifetime mechanisms; do not infer a native timeline fence or deferred-retirement implementation solely from a tier label.
- **Memory residency** is explicit: `DeviceLocal` (default), `HostVisible` (upload/readback), `Sparse` (Tier 5 only — Black-Mesh page tables).
- **Formats validate per backend.** A backend that cannot represent a requested format rejects the request; it never silently substitutes.

## 6. SYNCHRONIZATION MODEL

- Every device exposes a **monotonically increasing fence value**: `Submit()` returns the value the work will signal; callers poll `CompletedValue()` or host-wait via `WaitForValue()`.
- Fence semantics are normative; the current mechanism is backend-specific and is not uniformly implemented as native timeline synchronization. Some lower-tier/browser backends use emulation or immediate-mode completion paths; consult each backend implementation and the current status ledger. Do not assume non-blocking scene-update behavior is identical on every backend.
- Swap chain: one swap chain per device in v1 (current engine scope); the frame-graph contract generalizes presentation later without breaking device code.

## 7. COMMAND ENCODING

- Tier 3+ records into native command lists. Tier 1–2 backends implement the same `IDevice` interface over immediate-mode calls and report their emulation tier honestly. The engine's draw loop (record → submit → present → signal) is identical on every tier; only the encoder's internals differ.

## 8. FRAME GRAPH (data, not code — per the Master Plan)

Passes *declare* resource usage (reads/writes); the scheduler resolves barriers, aliases, and render-pass merges. The RHI contract supplies the vocabulary (`BufferUsage`, `TextureUsage`, residency) and the fence semantics the scheduler plans against. The frame-graph contract document is a Phase 1.0 deliverable and will amend, not break, this document.

## 9. SHADER STRATEGY (open questions — tracked, not hidden)

Article Zero forbids third-party runtime code, so shader ingestion is a real research question per backend:

| Backend | Current v1 approach | Remaining scope |
|---|---|---|
| Direct3D | OS `d3dcompiler_47.dll` (Windows-provided; zero bytes shipped by us) | Broader shader ingestion/permutation system is future work |
| Vulkan | Canonical GLSL compiled to SPIR-V at build time via `glslc`; backend matches canonical source | General source ingestion beyond the canonical modules remains open |
| OpenGL | GLSL source strings compiled by the driver | Version-specific dialect/reduced-path coverage per tier |
| OpenGL ES | Intended GLSL ES source path | Backend is unmigrated; Android/EGL device verification remains open |
| WebGL | ESSL 300 (WebGL 2) and ESSL 100 (WebGL 1) canonical sources | Broader shader/material system remains open |
| WebGPU | Canonical WGSL through the browser platform boundary | Broader shader/material system remains open |

Permutation budget stays tiny by design (afternoon pillar): fewer shader permutations than any competitor, precached on background pipes.

## 10. ORIGINAL MIGRATION PLAN (historical; see current status links above)

The table below records the original 2026-11-13 sequencing proposal. Implemented-family status and remaining platform/version verification are maintained in `CURRENT_STATUS.md` and `BACKEND_OPEN_TASKS.md`; do not treat this historical sequence as a current task list.

| Step | Original planned work | Gate recorded at planning time |
|:---:|:---|:---|
| 1 | D3D12 renderer re-home behind `IDevice` | user visual re-verification + 8/8+ tests |
| 2 | Vulkan device/swapchain/pipeline/encoder | same demo on RTX 4060 and Linux if available |
| 3 | OpenGL 4.6 encoder | same demo and diagnostics |
| 4 | GLES 3.2 / WebGPU host paths | per-platform demo |
| 5 | Ancient reduced tiers | honest capability table |

Metal was dropped by Director directive. OpenGL ES remains unmigrated pending mobile device verification.

## 11. CONTRACT CHANGE RULES

1. Only the Contract Owner amends this document; backends never widen it unilaterally.
2. Every amendment updates `rhi_capabilities_tests.cpp` in the same commit.
3. The public RHI surface only ever shrinks or stays flat unless the Director approves growth (Pillar 4).
4. When in doubt: Article Zero, the honesty rule, and the tiers decide.

## 12. CHANGELOG



### v1.7 (2026-11-14 — D3D12 device-local buffers via sub-allocated placement slabs)
- No handle, enum, or desc surface changed: `BufferDesc.residency` already declared `DeviceLocal`; the D3D12 backend **honors** it and the renderer now requests it on D3D12 only. This deliberately lifts part of the §-listed v1 "upload-heap-only buffers" limit, measured first per the open-tasks rule.
- Mechanism (D3D12 only): device-local buffers are **sub-allocated ranges of placed 64 MiB mega-buffer slabs** (one heap + one `CreatePlacedResource` per slab, created lazily; a VB/IB needs only a GPU virtual address range, so there is **no per-buffer placement alignment** — 256-byte sub-allocation). Freed ranges are fence-tagged at Submit and reused first-fit. Initial contents ride a 64 MiB upload-heap **staging ring**: copies are recorded into the next `BeginCommandList` ahead of any draw (one COMMON→COPY_DEST→COMMON barrier pair per touched slab), spans fence-tagged at Submit, no CPU wait per buffer. Arena/staging exhaustion fails honestly, never fakes.
- Rejected intermediates, kept in the record: per-buffer synchronous staging (measured slower, reverted); committed resources per buffer (measured slower — heap commit dominates); per-buffer placed resources at 64 KiB alignment (correct but ~60 KiB wasted per small mesh; exhausted at ~3k unique meshes); 4 KiB per-buffer placement (driver-accepted but **silently wrong pixels** — refused; a driver silently accepting an invalid placement is exactly what Refuse-don't-fake exists for).
- **Measured verdict (RTX 4060, same-session A/B, 30-upload batches and frame workloads):** upload throughput 47/49/166 µs per upload vs HostVisible 142/155/349 µs at 4 KiB/64 KiB/1 MiB (2.1–3.2×). Frame-level validation (renderer mesh buffers on D3D12 through the arena): structural-churn 3k **−27.8%** (2.143 → 1.548 ms median), shared-static +5.6% and transform-mutation +3.0% — within session noise. Suite 17/17 in Debug and Release; identical reference-triangle pixels both residencies.
- **Renderer default:** mesh buffers are DeviceLocal **only where the backend honors it honestly** — the renderer checks the backend API and keeps explicit HostVisible on the seven backends that would silently downgrade (Vulkan/GL/D3D11/D3D9/WebGL/WebGPU serve host-visible memory for DeviceLocal today). Their staging is future work.
- Tests updated in the same commit (rule 2): `rhi_d3d12_tests` renders the reference triangle twice — HostVisible and DeviceLocal — with identical pixel assertions.
- **Vulkan device-local staging — IMPLEMENTED but BLOCKED (2026-11-14):** the Vulkan backend now also implements the device-local path (sub-allocated 64 MiB device-local slabs + 64 MiB host-visible staging ring; `vkCmdCopyBuffer` per buffer, one `VkBufferMemoryBarrier` TRANSFER→VERTEX_INPUT per touched slab). `CreateBuffer(DeviceLocal, initialData)` returns valid handles and the copies record. However `RecordPendingCopies`'s `vkCmdPipelineBarrier_` call **segfaults on the RTX 4060 / Vulkan loader when recorded at the START of the command buffer (before `vkCmdBeginRendering`)** — reproduced for global, per-buffer, and even zero-barrier pipeline barriers, so the struct is not the cause; it is the call position / dynamic-rendering command-buffer state. An identical `vkCmdPipelineBarrier_` call made **after** `vkCmdBeginRendering` (in `EndRenderPass`) executes fine. Without the barrier the copy is not visible to vertex/index fetch and the triangle renders as clear color, so the barrier is required for correctness. Investigation status: open. Until resolved, the renderer's `Api()==Vulkan` gate keeps Vulkan mesh buffers HostVisible, so the crashing path is not exercised in production. The integration test for the Vulkan device-local pass was prototyped (triangle rendered HostVisible + DeviceLocal) but is **disabled in the suite** because it triggers the crash; see `BACKEND_OPEN_TASKS.md` §4.1 and `HANDOFF-2026-11-14.md`.
- Raw evidence: `docs/benchmarks/2026-11-14.jsonl` (`type:"upload-bench"` rows for the three residency iterations; `opt:"4.1-frame-*"` rows for frame-level validation).

### v1.6 (2026-11-14 — documentation clarification only)
- No `IDevice` surface, capability tier, or normative requirement changed. Rule 2 (tests updated in the same commit) therefore does not require a `rhi_capabilities_tests.cpp` change for this amendment.
- §5 and §6 now state the truth precisely: destruction must respect in-flight GPU use, but the **mechanism varies by backend** (fence-tagged retirement on D3D12/Vulkan; immediate-mode, CPU-backed, or documented browser lifetime paths elsewhere). A tier label no longer implies a native timeline fence or identical non-blocking behavior on every backend.
- §3 gained the WebGL family row (Classic 2.0 / Minimal 1.0); §9 refresh lists the actual shader-ingestion strategy per backend; §10 is explicitly marked as the historical 2026-11-13 migration proposal, with live status delegated to `CURRENT_STATUS.md` and `BACKEND_OPEN_TASKS.md`.
- The implementation summary in the header now reflects all shipped backends and the current CTest snapshot.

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
- These three additions realize their documented reduced paths; other registered families/versions remain subject to their own implementation and verification gates.
- `IDevice::ReadSwapChainPixels` is used by native pixel-test suites for per-region
  8-bit RGBA readback. Browser WebGL/WebGPU validation reads through their host
  harnesses rather than exposing native swap-chain readback.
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
*Initially frozen 2026-11-13 by the Contract Owner under Director Kiacoder; v1.6 is a documentation clarification of the same contract. Files: `engine/rhi/rhi_types.h` (types) · `engine/rhi/rhi_capabilities.{h,cpp}` (registry) · `engine/rhi/rhi_device.{h,cpp}` (device contract + factory) · `engine/rhi/rhi_d3d12.{h,cpp}` (backend #1) · `tests/rhi_capabilities_tests.cpp` + `tests/rhi_d3d12_tests.cpp` (locks).*
