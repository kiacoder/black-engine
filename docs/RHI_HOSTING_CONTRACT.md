# BLACK ENGINE — RHI HOSTING CONTRACT (Remaining Families)
> Status: drafted 2026-11-13 · Contracts first (MASTER_PLAN: "the contracts are the engine; subsystems are plug-ins to them").
> Scope: OpenGL ES, WebGPU, WebGL (and the later D3D11/D3D9-10 legacy tier). Three backends (Direct3D 12, Vulkan, OpenGL) are already migrated and verified; this document governs the remaining families.

---

## 1. PURPOSE

The Director's directive is "support everything": six registered families with deployment priorities. Migrating WebGPU/WebGL/GLES differs structurally from the three shipped backends — each needs a **host** (browser or mobile OS) before a device even exists. This document fixes the boundary, capability tier, shader strategy, and verification gate for each, so implementation is a fill-in-the-blanks job rather than speculation.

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

**Consequences (honest):** GLES cannot be verified on this Windows desktop without ANGLE (a third-party runtime, forbidden by Article Zero); it must target Android/EGL with a device or emulator. WebGPU/WebGL cannot be compiled at all until a WASM toolchain exists. Both blockers are real, evidenced above, and must not be papered over with fake backends.

## 3. ARTICLE ZERO BOUNDARY ANALYSIS

- **The browser is the platform** for WebGPU/WebGL — same category as the OS for Win32/D3D12. The JS/HTML harness must be **first-party, written by the fleet**; no runtime libraries (Dawn, wgpu, three.js, gl-matrix, etc.) may ship.
- **Emscripten is a build toolchain** — same constitutional category as the C++ compiler and CMake. It may produce WASM; it must not inject third-party runtime code into the engine. The generated JS glue requires an explicit Article Zero review (runtime glue is not automatically "platform").
- **Android/EGL/GLES driver APIs are platform APIs** (like WGL/D3D12). The NDK's system headers are platform headers, staged into the build directory — never merged into the repo (precedent: `vulkan_core.h` staging).
- **Shader strategies must be first-party:** ESSL compiled by the driver; WGSL authored by the fleet and validated by a build-time tool if one becomes available. No third-party runtime translation layer.

## 4. PER-FAMILY CONTRACT

### 4.1 OpenGL ES (priority 4 — Advanced tier on 3.2)
- **Host:** Android NDK + EGL surface (`ANativeWindow`). Native Windows verification is blocked (§2).
- **Versions/tiers:** GLES 3.2 = Advanced; 3.0/3.1 = Modern; 2.0 = Minimal (registry is normative).
- **Shading:** ESSL source compiled by the driver; canonical v1 sources `engine/shaders/demo_es.vert/.frag` are `#version 320 es` (validated with glslc + spirv-val as a syntax/semantics proxy). GLES 3.0/2.0 dialects are separate later increments with their own honest feature tiers.
- **Backend shape:** reuse the OpenGL backend's structure (first-party WGL declarations swap to EGL; VAO/VBO/UBO/FBO depth path adapted); same `IDevice` surface, same fence-tagged retirement policy (binary-fence emulation reported honestly).
- **Verification gate:** `adb` device or emulator attached → build an Android target → 30-frame hidden-surface suite + user flight on device. **Blocked until a device exists** (evidence §2).

### 4.2 WebGPU (priority 5 — Modern tier)
- **Host:** browser (`navigator.gpu`) via a first-party JS/HTML harness + WASM engine module. No native WebGPU runtime is permitted.
- **Features:** compute + offscreen chains; no indirect draw, no async-compute queues, no timeline fences, no sparse residency (normative registry). Reduced render path, never a claimed Crown.
- **Shading:** WGSL authored first-party; validation tooling decision open (no naga/tint CLI present). Sources are **drafts until validated** — no unverified shader may be called "working".
- **Verification gate:** Emscripten installed + Article Zero review of JS glue → Chromium headless smoke test with pixel readback → manual browser check. **Blocked until Emscripten exists** (evidence §2).

### 4.3 WebGL (priority 6 — Classic on 2.0 / Minimal on 1.0)
- **Host:** browser `WebGL2RenderingContext` / `WebGLRenderingContext` via the same first-party harness. WebGL is a browser-provided projection of GLES; no compute shaders ever (registry says so).
- **Shading:** ESSL 300 (WebGL 2) / ESSL 100 (WebGL 1) authored first-party; no validation tool on this machine yet — drafts until a browser compile check exists.
- **Verification gate:** same harness as WebGPU + a browser compile check of all shader variants. **Blocked on the same toolchain.**

### 4.4 Legacy D3D tier (later, priorities implicit)
- D3D11 fallback and the ancient D3D9/10 tier remain on the roadmap (Director: "everything"). Each gets its own honest feature tier (Minimal/Classic), its own shader-dialect ingestion, and never constrains modern backend contracts. Contract drafted when its milestone opens.

## 5. COMMON GATES (all remaining families)

1. Every backend implements `IDevice` fully or documents its reduced feature tier honestly — no fake success, no placeholder devices (Refuse-don't-fake).
2. Retirement/sync semantics identical to the three shipped backends: destroyed resources live until submitted work provably completes.
3. Per-backend 30-frame hidden-surface/window suite with **pixel-readback assertions** (the hardening step also queued for the three shipped backends).
4. User visual flight test on the host platform before the family is marked verified.
5. `CompiledBackends()` and `docs/CURRENT_STATUS.md` updated in the same commit; no claim outruns the measurement.

## 6. SEQUENCING

| Step | Work | Gate / blocker |
|:---:|---|---|
| 1 | This contract + validated ESSL 320 sources (shipped this session) | ✅ done |
| 2 | Emscripten install + Article Zero review of generated JS glue (Director decision) | browser families unblocked |
| 3 | Android device/emulator available (`adb devices` non-empty) | GLES verification unblocked |
| 4 | GLES backend (Android/EGL target) | 30-frame suite on device |
| 5 | WebGPU backend + first-party browser harness | headless Chromium + pixel readback |
| 6 | WebGL backend (2.0 then 1.0) | browser compile check per variant |
| 7 | D3D11 / ancient tier | later milestone |

## 7. WHAT THIS SESSION CLAIMS — AND DOES NOT

- ✅ Claims: hosting contract frozen with evidence-backed blockers; ESSL 320 canonical sources authored and validated (glslc compile + spirv-val); registry/documentation honest.
- ❌ Does **not** claim: any new backend migrated, any browser build, any Android/GLES device run, any WGSL/WebGL shader working. Those are gated on the tooling/devices above.

*Owner: Contract Owner (lead session). Amendment rules: same as `RHI_CONTRACT.md` §11 — tests updated in the same commit, no unilateral widening.*
