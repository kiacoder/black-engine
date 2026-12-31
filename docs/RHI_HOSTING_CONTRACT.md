# BLACK ENGINE — RHI HOSTING CONTRACT (Historical Bring-up Record)

**2026-11-21 status note:** This is historical hosting contract evidence. For current cross-backend shader resource layout and graphics binding support, read [RHI_CONTRACT.md](RHI_CONTRACT.md) and [H0.1C.2](BLACK_HORIZON_H0_1C_2.md); current native GPU readback checks passed in both Debug/Release.
> Drafted 2026-11-13. This document records the hosting/bring-up plan as it stood on that date; it is not the current backend inventory. Current status: [`CURRENT_STATUS.md`](CURRENT_STATUS.md); active development tasks: [Black Forge](BLACK_FORGE_TASK_ROADMAP.md); audit findings: [Bug Towers](PUBLIC_ISSUES.md); dated Black-Mesh optimization ledger: [`BACKEND_OPEN_TASKS.md`](BACKEND_OPEN_TASKS.md). Preserve dated environment observations below as history.

---

## 1. PURPOSE

The Director's directive is "support everything": six registered families with deployment priorities. Migrating WebGPU/WebGL/GLES differs structurally from the original native backends — each needs a **host** (browser or mobile OS) before a device even exists. This document fixes the boundary, capability tier, shader strategy, and verification gate for each, so implementation is a fill-in-the-blanks job rather than speculation.

> **Dated document (written 2026-11-13):** at that time D3D12/Vulkan/OpenGL were the only shipped backends. The engine now has **eight backend implementations across five families** (see [`CURRENT_STATUS.md`](CURRENT_STATUS.md)); this file is retained as the historical hosting/bring-up plan, not the live task list (§6 marks the sequencing superseded).

## 2. ENVIRONMENT AUDIT (evidence, 2026-11-13)

| Capability | Result | Evidence |
|---|---|---|
| Vulkan loader | ✅ present | `C:\Windows\System32\vulkan-1.dll`, instance 1.4.321 |
| NDK shader tools | ✅ present | `Android/Sdk/ndk/28.2.13676358/shader-tools/windows-x86_64/` (glslc, spirv-val) |
| GLES3 + EGL headers | ✅ present | NDK sysroot `usr/include/GLES3/gl3.h`, `EGL/egl.h` |
| Android platform tools | ✅ present | `Android/Sdk/platform-tools/adb.exe` |
| Android device / emulator | ❌ **none attached** | `adb devices` → empty device list |
| Emscripten / emcc | ❌ **not installed** | `which emcc emcmake` → empty; no `C:\emsdk`, no `C:\emscripten` |
| Native EGL on Windows | ❌ **absent** | no `libEGL.dll` / `libGLESv2.dll` in `System32` |
| WebGPU-capable browsers | ✅ present | Chrome + Edge installed |
| ESSL 320 shader validation | ✅ working | `glslc --target-env=opengl` + `spirv-val` on `engine/shaders/demo_es.*` |

**Consequences at the 2026-11-13 audit:** GLES could not be verified on this Windows desktop without ANGLE (a third-party runtime, forbidden by Article Zero); it had to target Android/EGL with a device or emulator. Later that day WebGL was unblocked (emcc + first-party GLES2 headers). WebGPU remained blocked by the initial Article Zero verdict on the third-party port until the compliant first-party shim was implemented (section 4.2). See the current qualification boundary below.

### 2.1 WASM smoke test (2026-11-13, verified)
First-party `tools/browser/wasm_smoke.cpp` (only `<GLES2/gl2.h>` + `<emscripten.h>`) compiled with:
`emcc -sMAX_WEBGL_VERSION=2 -sWASM=1 -sMODULARIZE=1 -sEXPORT_NAME=createBlackEngine -o ...`
Produced `be_wasm_smoke.wasm` (1,204 bytes) + generated JS glue (64,745 bytes) with **no third-party library imports**. Glue review checklist 1–3: emitted JS is Emscripten toolchain output (dual MIT/NCSA-licensed toolchain code, same category as a compiler runtime), no bundled libraries — verdict recorded; checklist item 4 (headless-browser run) remains open.

## 3. ARTICLE ZERO BOUNDARY ANALYSIS

The bounded asset-ingress exceptions in [Article Zero](MASTER_PLAN.md#article-zero--original-runtime) are separate and do not permit third-party browser/graphics runtime or translation layers here.

- **The browser is the platform** for WebGPU/WebGL — same category as the OS for Win32/D3D12. The JS/HTML harness must be **first-party, written by the fleet**; no runtime libraries (Dawn, wgpu, three.js, gl-matrix, etc.) may ship.
- **Emscripten is a build toolchain** — same constitutional category as the C++ compiler and CMake. It may produce WASM; it must not inject third-party runtime code into the engine. The generated JS glue requires an explicit Article Zero review (runtime glue is not automatically "platform").
- **Android/EGL/GLES driver APIs are platform APIs** (like WGL/D3D12). The NDK's system headers are platform headers, staged into the build directory — never merged into the repo (precedent: `vulkan_core.h` staging).
- **Shader strategies must be first-party:** ESSL compiled by the driver; WGSL authored by the fleet and validated by a build-time tool if one becomes available. No third-party runtime translation layer.

## 4. PER-FAMILY CONTRACT

### Current qualification boundary (2026-12-25)

The browser implementations are experimental RHI sample previews, not native renderer parity. [Browser workflow run 51797577059](https://github.com/kiacoder/black-engine/actions/runs/51797577059) at main commit e1d3afd (2026-12-25) passed all seven jobs: Emscripten 4.0.9 and 7.0.0 compiled, linked and validated WebGL 1, WebGL 2 and WebGPU; all four hosted WebGL smoke lanes passed. Hosted WebGPU runtime was NOT RUN on the three WebGPU lanes because no adapter was available. The exact CI-built WebGPU artifacts (4.0.9: 17853381274; 7.0.0: 17853226533) passed all eight strict local Chrome scenarios on THINKCOCO after manifest and hash verification, with zero device errors. See [platform build evidence](PLATFORM_BUILD.md#experimental-browser-preview). These are experimental sample-preview results, not native renderer or full scene parity. WebGPU uses the first-party C ABI/JS shim described in section 4.2 (not a third-party WebGPU port). The browser CI invokes the production smoke runner on the generated artifacts and must prove the requested API, not substitute a different one. The dated architecture and verification records below remain historical.

### 4.0 WASM host architecture (WebGPU + WebGL shared, original proposal)
- emcc builds the engine (or a thin host target) to WASM with `-sMODULARIZE -sEXPORT_NAME=createBlackEngine`; the engine's C++ WebGPU backend calls Emscripten's **C WebGPU header** (`<webgpu/webgpu.h>`, toolchain-provided platform ABI) — no JS graphics library, no Dawn/wgpu runtime shipped.
- The **first-party JS harness** (`tools/browser/harness-draft.html`, DRAFT until emcc builds it) was intended to own the canvas, drive `requestAnimationFrame`, forward resize/key/mouse events through an explicit flat C ABI (`BE_Init`, `BE_Frame`, `BE_Resize`, `BE_Key`, `BE_Look`), and report module absence honestly instead of faking a frame.
- **Article Zero review checklist for generated glue** (before any browser family can be called verified): (1) identify every byte emcc emits that executes at runtime; (2) classify toolchain glue vs third-party runtime code; (3) confirm no bundled libraries; (4) record the verdict here with evidence.
- The Win32 `wWinMain`/window path cannot compile to WASM; a host-agnostic entry point (flat ABI above) is required. That entry point is a contract change and goes through the Contract Owner.

### 4.1 OpenGL ES (priority 4 — Advanced tier on 3.2)
- **Host:** Android NDK + EGL surface (`ANativeWindow`). Native Windows verification is blocked (§2).
- **Versions/tiers:** GLES 3.2 = Advanced; 3.0/3.1 = Modern; 2.0 = Minimal (registry is normative).
- **Shading:** ESSL source compiled by the driver; canonical v1 sources `engine/shaders/demo_es.vert/.frag` are `#version 320 es` (validated with glslc + spirv-val as a syntax/semantics proxy). GLES 3.0/2.0 dialects are separate later increments with their own honest feature tiers.
- **Backend shape:** reuse the OpenGL backend's structure (first-party WGL declarations swap to EGL; VAO/VBO/UBO/FBO depth path adapted); same `IDevice` surface, same fence-tagged retirement policy (binary-fence emulation reported honestly).
- **Verification gate:** `adb` device or emulator attached → build an Android target → 30-frame hidden-surface suite + user flight on device. **Blocked until a device exists** (evidence §2).

### 4.2 WebGPU (priority 5 — Modern tier) — ✅ **backend #5 MIGRATED & headless pixel-verified (2026-11-13 night)**
- **Host:** browser (`navigator.gpu`) via a first-party JS/HTML harness + WASM engine module. No native WebGPU runtime is permitted.
- **Features:** compute + offscreen chains; no indirect draw (refused in the shim), no async-compute queues, no timeline fences, no sparse residency (normative registry). Reduced render path, never a claimed Crown.
- **⚖️ Article Zero verdict (evidence-backed, upheld):** Emscripten's WebGPU path is `--use-port=emdawnwebgpu`, which downloads **Dawn-derived third-party runtime code**. Third-party runtime code is forbidden — **the port was not used anywhere**.
- **Implemented compliant path:** first-party C ABI declarations (`engine/rhi/rhi_webgpu_abi.h`) + first-party `--js-library` shim (`tools/browser/webgpu_shim.js`) on `navigator.gpu`. Note: the toolchain sysroot ships no `webgpu.h` at all (it exists only via the banned port), so the first-party ABI was mandatory, not optional. Backend: `engine/rhi/rhi_webgpu.cpp` (Modern tier honestly reported; fences via `queue.onSubmittedWorkDone` — real async retirement, no host blocking; destroyed resources retire fence-tagged; readback via a persistent per-frame snapshot texture because the swapchain texture rotates per task).
- **Shading:** WGSL authored first-party; canonical module enforced byte-identical between `renderer.cpp` (`"wgsl"` row) and the backend (memcmp, same discipline as every backend); browser `createShaderModule` compile check surfaced through device errors — **validated: zero WGSL compile errors, zero device errors across the verification run.**
- **✅ Verification evidence (2026-11-13 night):** WASM build produced a 56,335-byte `.wasm` + 18,637-byte toolchain glue (no ports, no libraries). Verification is driven by the first-party CDP driver `tools/browser/verify_webgpu.mjs` (Node stdlib only) because plain real-time headless pumps no tasks without an attached client and virtual-time adapter acquisition is racy (GPU-process IPC vs the virtual-time controller — both failure modes evidenced during bring-up). Driver result on headless Chromium: **`BE_VERIFY: PASS | pixel(124,100)=110,112,243 | delta=436 | deviceErrors=0`** after 3 frames through the full acquire/render/present path. Native Windows CTest remained **11/11 in Debug and Release (2026-11-13 snapshot; the current suite is 18 registered / 17 enabled passed / 1 disabled in both configs)**.
- **Remaining at the 2026-11-13 snapshot:** the Director manual browser flight pass (controls, M/N, resize). Automated pixel verification did not substitute for it. Current experimental preview qualification is recorded above; full native renderer parity is not claimed.

### 4.3 WebGL (priority 6 — Classic on 2.0 / Minimal on 1.0) — ✅ **backend #4 MIGRATED & headless-verified**
- **Host:** browser `WebGL2RenderingContext` / `WebGLRenderingContext` via the same first-party harness. WebGL is a browser-provided projection of GLES; no compute shaders ever (registry says so).
- **Shading:** ESSL 300 (WebGL 2) / ESSL 100 (WebGL 1) authored first-party; the original draft had no validation tool. Current real browser smoke evidence is recorded above.
- **Implementation:** `engine/rhi/rhi_webgl.cpp` (first-party GLES3 calls, ESSL 300 dialect `glsl-es`, UBO push-constant emulation, native WebGL2 sync markers with zero-timeout polling; explicit synchronous waits may still use `glFinish`), `apps/wasm/wasm_main.cpp` (flat C ABI host entry with explicit `emscripten_webgl_create_context` — Emscripten 7 no longer auto-creates the context), `tools/browser/harness.html` (first-party JS host), `tools/browser/build_wasm.ps1` (`em++`, `-sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2`, no ports, no libraries).
- **✅ Verification evidence (2026-11-13):** WASM build produced 56,589-byte `.wasm` + 25,847-byte toolchain glue. Headless Chromium (SwiftShader) ran the harness: `Black Engine [WebGL 2.0] | 754x480 | 3 frames rendered`; pixel readback at (294,240) = (113,109,244) vs clear (6,9,14), delta=437, `glGetError()=0` → **`BE_VERIFY: PASS`**. Native Windows CTest remained **11/11 in Debug and Release after the conditional-compilation changes (2026-11-13 snapshot; current suite is 18 registered / 17 enabled passed / 1 disabled)**.
- **✅ User visual check (2026-11-13 night):** the Director opened the page in a browser — "working. perfectly." **Remaining (as of 2026-11-13):** WebGL 1.0 (Minimal tier), pixel-readback assertions for the native backends (then D3D12/Vulkan/OpenGL; the suite has since grown to eight implementations), WebGPU first-party shim, GLES on device.

### 4.4 Legacy D3D tier (later, priorities implicit)
- D3D11 fallback and the ancient D3D9/10 tier remain on the roadmap (Director: "everything"). Each gets its own honest feature tier (Minimal/Classic), its own shader-dialect ingestion, and never constrains modern backend contracts. Contract drafted when its milestone opens.

## 5. COMMON GATES (all remaining families)

1. Every backend implements `IDevice` fully or documents its reduced feature tier honestly — no fake success, no placeholder devices (Refuse-don't-fake).
2. Retirement/sync semantics follow the RHI contract: every backend implements the same `IDevice` surface; the exact mechanism varies by backend (fence-tagged lazy release on D3D12/Vulkan, documented lifetime paths elsewhere — contract v1.6) but destroyed resources never live past provably-submitted work.
3. Per-backend 30-frame hidden-surface/window suite with **pixel-readback assertions** (the hardening step also queued for the native backends).
4. User visual flight test on the host platform before the family is marked verified.
5. `CompiledBackends()` and `docs/CURRENT_STATUS.md` updated in the same commit; no claim outruns the measurement.

## 6. SEQUENCING (2026-11-13 bring-up plan — superseded)

> Later work completed several rows: WebGPU (#5), WebGL 1.0, D3D11 and D3D9 backends all shipped after this plan; see [`CURRENT_STATUS.md`](CURRENT_STATUS.md) and [Black Forge](BLACK_FORGE_TASK_ROADMAP.md); dated measurements remain in [`BACKEND_OPEN_TASKS.md`](BACKEND_OPEN_TASKS.md). The rows below are retained as the dated plan, not as the live task list.

| Step | Work | Gate / blocker |
|:---:|---|---|
| 1 | This contract + validated ESSL 320 sources (shipped this session) | ✅ done |
| 2 | ✅ Emscripten 7.0.0 installed/activated; WASM smoke test + glue review (this session) | WebGL unblocked; WebGPU port rejected by Article Zero |
| 3 | Android device/emulator available (`adb devices` non-empty) | GLES verification unblocked |
| 4 | ✅ **WebGL backend migrated** (first-party C++ → WASM) | headless Chromium pixel readback PASS; Director browser pass completed 2026-11-13 |
| 5 | ✅ WebGPU backend + first-party WebGPU C ABI/JS shim (no emdawnwebgpu port) — shipped later | CDP pixel verification PASS + Director browser pass |
| 6 | GLES backend (Android/EGL target) — when the Director connects a device | 30-frame suite on device |
| 7 | ✅ D3D11 fallback / D3D9 Minimal tiers — shipped later (D3D10-class hardware served by D3D11 FL 10_x) | Director demo passes still open |

## 7. WHAT THIS SESSION CLAIMS — AND DOES NOT

- ✅ Claims **as of 2026-11-13**: hosting contract with evidence-backed blockers; emsdk 7.0.0 installed/activated; WebGL backend #4 headless-verified with pixel readback; ESSL 320 canonical sources validated; native CTest 11/11 at that date; registry/documentation honest.
- ❌ Did **not** claim **at that date**: any other new backend migrated, any browser build beyond WebGL, any Android/GLES device run, any WGSL shader working. Several of those were subsequently shipped (WebGPU, WebGL 1.0, D3D11, D3D9); the 11/11 figure is historical — the current suite is 18 registered / 17 enabled passed / 1 disabled in Debug and Release.
- The Android/GLES device gate remains the one still open from this plan.

*Owner: Contract Owner (lead session). Amendment rules: same as `RHI_CONTRACT.md` §11 — tests updated in the same commit, no unilateral widening.*
