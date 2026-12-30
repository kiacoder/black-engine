# Black Engine — Universal Platform Roadmap

**Roadmap consolidation (2026-12-30):** [Black Forge](BLACK_FORGE_TASK_ROADMAP.md) is the unified development task inventory. This document retains detailed scope, original IDs and dated evidence; reconcile task status in the Forge. [Bug Towers](PUBLIC_ISSUES.md) remains separate.

**Project history:** [Founding dates, development phases and evidence](BLACK_ENGINE_HISTORY.md) · [288-commit historical ledger](BLACK_ENGINE_COMMIT_LEDGER_2026-12-22.md).

**Cross-platform asset import:** [Black Asset Pipeline](BLACK_ASSET_PIPELINE_ROADMAP.md) assigns every selected format/capability a milestone; require Windows and Linux evidence and separately qualify native GPU paths.

## Keep the baked sky optional across tiers (2026-12-20)

The new scene data is backend-neutral, but the playable native demo is verified on Windows Vulkan only. The standalone game CPU fallback is not Linux presentation or renderer parity. Future tiers must choose a verified sky path or fallback, not imply all assets run everywhere.

[Current sky coverage](PROJECT_HORIZON_CUMULUS_SKY.md)

## Future systems and discoveries — 2026-12-16

The [future systems roadmap](BLACK_ENGINE_FUTURE_SYSTEMS_ROADMAP.md) records the console-hosted editor, Black Studio VR, Black Compute CPU/server workers, Black Live cross-device collaboration and Black Device Simulator. Adds 140 open FUT tasks across five areas. Total roadmap inventory: 1,171 entries (746 historical + 64 LNX + 221 UNI + 140 FUT), with overlapping dependencies. No mandatory hardware purchases; Apple deferred; console/VR claims require real-device evidence and authorized access. First preserve Windows and finish Linux presentation; prototype bounded CPU build workers and shared editor contracts. Server capacity is unverified; no deployment or release authorized by this document.

2026-12-16. Proposed expansion; not a support claim. Preserve all 746 historical master tasks and 64 LNX tasks. New UNI tracks extend rather than replace them; overlapping Linux work is qualified by reference to LNX evidence, not counted as new implementation.

## Policy and dependencies

Apple targets (Metal, Cocoa, UIKit, MoltenVK, macOS/iOS/iPadOS) are deferred indefinitely: no Apple hardware, paid membership or Apple build requirement. Console proprietary SDK work is blocked until legitimate access and hardware; Steam Deck uses Linux. Vulkan SC is research/qualification only, not a safety certification claim. Retro APIs are feasibility targets; do not promise modern features. Compatibility layers are optional external integrations, not independent native RHI implementations. No unauthorized SDKs or redistribution. First-party platform interfaces remain primary. No GPU stress tests on overheated devices.

Order: ARC contracts and Windows regression -> existing Linux WSI and presentation -> Android and web -> modern RHI parity -> XR and handheld -> legacy and embedded -> restricted consoles when unlocked. Apple remains deferred. Each backend must report unsupported features explicitly. Tier 0 CPU, tier 1 legacy, tier 2 programmable, tier 3 modern, tier 4 advanced; Black Mesh/Horizon fallback required, never universal feature parity by assertion.

Status vocabulary: planned, partial, verified probe, qualified runtime, release-qualified, blocked/deferred. All new tasks below are open; existing implementations require audit rather than duplication. Each task requires source/build evidence and applicable test results; SDK-blocked tasks remain open. No release without approval.

## Universal architecture (12 tasks)

- [ ] **UNI-ARC-001** Audit existing RHI implementations and actual feature coverage.
- [ ] **UNI-ARC-002** Define stable platform lifecycle and ownership contracts.
- [ ] **UNI-ARC-003** Separate graphics device from window and presentation interfaces.
- [ ] **UNI-ARC-004** Define capability negotiation and feature tiers.
- [ ] **UNI-ARC-005** Define portable shader IR and reflection contracts.
- [ ] **UNI-ARC-006** Define resource format and synchronization translation rules.
- [ ] **UNI-ARC-007** Implement backend registry and explicit runtime selection.
- [ ] **UNI-ARC-008** Define portable input/audio/storage/network services.
- [ ] **UNI-ARC-009** Define x86, x64, ARM32, ARM64 and RISC-V build matrix.
- [ ] **UNI-ARC-010** Define memory budgets and device-loss recovery.
- [ ] **UNI-ARC-011** Define plugin ABI and optional dependency policy.
- [ ] **UNI-ARC-012** Build conformance fixtures shared by every backend.

## Graphics API qualification (48 tasks)

- [ ] **UNI-RHI-001** Vulkan: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-002** Vulkan: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-003** Vulkan: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-004** Direct3D 12: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-005** Direct3D 12: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-006** Direct3D 12: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-007** Direct3D 11: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-008** Direct3D 11: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-009** Direct3D 11: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-010** Direct3D 10: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-011** Direct3D 10: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-012** Direct3D 10: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-013** Direct3D 9: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-014** Direct3D 9: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-015** Direct3D 9: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-016** OpenGL 4.x: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-017** OpenGL 4.x: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-018** OpenGL 4.x: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-019** Legacy OpenGL: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-020** Legacy OpenGL: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-021** Legacy OpenGL: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-022** OpenGL ES: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-023** OpenGL ES: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-024** OpenGL ES: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-025** Metal (Apple deferred): inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-026** Metal (Apple deferred): implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-027** Metal (Apple deferred): qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-028** WebGPU: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-029** WebGPU: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-030** WebGPU: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-031** WebGL 2: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-032** WebGL 2: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-033** WebGL 2: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-034** WebGL 1: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-035** WebGL 1: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-036** WebGL 1: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-037** DirectDraw: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-038** DirectDraw: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-039** DirectDraw: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-040** Glide: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-041** Glide: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-042** Glide: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-043** Software rasterizer: inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-044** Software rasterizer: implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-045** Software rasterizer: qualify presentation/offscreen output, fallback tier and reference scene.
- [ ] **UNI-RHI-046** Vulkan SC (specialized qualification required): inventory API, SDK, license, feature limits and existing implementation.
- [ ] **UNI-RHI-047** Vulkan SC (specialized qualification required): implement or repair device, resource, shader and draw path appropriate to API.
- [ ] **UNI-RHI-048** Vulkan SC (specialized qualification required): qualify presentation/offscreen output, fallback tier and reference scene.

## Windowing and display (36 tasks)

- [ ] **UNI-WIN-001** Win32: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-002** Win32: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-003** Wayland: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-004** Wayland: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-005** X11 / Xlib: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-006** X11 / Xlib: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-007** X11 / XCB: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-008** X11 / XCB: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-009** Cocoa / AppKit (Apple deferred): define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-010** Cocoa / AppKit (Apple deferred): implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-011** UIKit (Apple deferred): define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-012** UIKit (Apple deferred): implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-013** Android NativeWindow: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-014** Android NativeWindow: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-015** HTML Canvas / DOM: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-016** HTML Canvas / DOM: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-017** DRM / KMS / GBM: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-018** DRM / KMS / GBM: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-019** DirectFB: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-020** DirectFB: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-021** QNX Screen: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-022** QNX Screen: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-023** HarmonyOS NativeWindow: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-024** HarmonyOS NativeWindow: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-025** Fuchsia Scenic / Flatland: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-026** Fuchsia Scenic / Flatland: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-027** Haiku Application Kit: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-028** Haiku Application Kit: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-029** Mir via Wayland compatibility: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-030** Mir via Wayland compatibility: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-031** CoreWindow / WinUI (separate integration paths): define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-032** CoreWindow / WinUI (separate integration paths): implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-033** Linux framebuffer: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-034** Linux framebuffer: implement or qualify native adapter, input, resize, teardown and smoke test.
- [ ] **UNI-WIN-035** Headless: define supported lifecycle, surface and dependency contract.
- [ ] **UNI-WIN-036** Headless: implement or qualify native adapter, input, resize, teardown and smoke test.

## Console and handheld (21 tasks)

- [ ] **UNI-CON-001** Xbox Series X/S: verify legitimate SDK/access, hardware and distribution prerequisites.
- [ ] **UNI-CON-002** Xbox Series X/S: implement platform lifecycle, graphics, controller and storage adapter when prerequisites met.
- [ ] **UNI-CON-003** Xbox Series X/S: qualify packaged game, suspend/resume, performance and platform compliance.
- [ ] **UNI-CON-004** Xbox One: verify legitimate SDK/access, hardware and distribution prerequisites.
- [ ] **UNI-CON-005** Xbox One: implement platform lifecycle, graphics, controller and storage adapter when prerequisites met.
- [ ] **UNI-CON-006** Xbox One: qualify packaged game, suspend/resume, performance and platform compliance.
- [ ] **UNI-CON-007** PlayStation 5: verify legitimate SDK/access, hardware and distribution prerequisites.
- [ ] **UNI-CON-008** PlayStation 5: implement platform lifecycle, graphics, controller and storage adapter when prerequisites met.
- [ ] **UNI-CON-009** PlayStation 5: qualify packaged game, suspend/resume, performance and platform compliance.
- [ ] **UNI-CON-010** PlayStation 4: verify legitimate SDK/access, hardware and distribution prerequisites.
- [ ] **UNI-CON-011** PlayStation 4: implement platform lifecycle, graphics, controller and storage adapter when prerequisites met.
- [ ] **UNI-CON-012** PlayStation 4: qualify packaged game, suspend/resume, performance and platform compliance.
- [ ] **UNI-CON-013** Nintendo Switch: verify legitimate SDK/access, hardware and distribution prerequisites.
- [ ] **UNI-CON-014** Nintendo Switch: implement platform lifecycle, graphics, controller and storage adapter when prerequisites met.
- [ ] **UNI-CON-015** Nintendo Switch: qualify packaged game, suspend/resume, performance and platform compliance.
- [ ] **UNI-CON-016** Nintendo Switch 2: verify legitimate SDK/access, hardware and distribution prerequisites.
- [ ] **UNI-CON-017** Nintendo Switch 2: implement platform lifecycle, graphics, controller and storage adapter when prerequisites met.
- [ ] **UNI-CON-018** Nintendo Switch 2: qualify packaged game, suspend/resume, performance and platform compliance.
- [ ] **UNI-CON-019** Steam Deck: verify legitimate SDK/access, hardware and distribution prerequisites.
- [ ] **UNI-CON-020** Steam Deck: implement platform lifecycle, graphics, controller and storage adapter when prerequisites met.
- [ ] **UNI-CON-021** Steam Deck: qualify packaged game, suspend/resume, performance and platform compliance.

## Compatibility and integrations (26 tasks)

- [ ] **UNI-INT-001** MoltenVK (Apple deferred): document role, supported combinations, license and version policy.
- [ ] **UNI-INT-002** MoltenVK (Apple deferred): optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-003** DXVK: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-004** DXVK: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-005** VKD3D-Proton: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-006** VKD3D-Proton: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-007** ANGLE: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-008** ANGLE: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-009** Zink: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-010** Zink: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-011** Lavapipe: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-012** Lavapipe: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-013** SwiftShader: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-014** SwiftShader: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-015** OpenXR: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-016** OpenXR: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-017** EGL: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-018** EGL: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-019** WGL: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-020** WGL: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-021** GLX: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-022** GLX: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-023** SDL3: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-024** SDL3: optional integration and bounded compatibility smoke tests.
- [ ] **UNI-INT-025** GLFW: document role, supported combinations, license and version policy.
- [ ] **UNI-INT-026** GLFW: optional integration and bounded compatibility smoke tests.

## Mobile and web (16 tasks)

- [ ] **UNI-MOB-001** Android ARM64 NDK toolchain and APK.
- [ ] **UNI-MOB-002** Android ARM32 optional legacy feasibility.
- [ ] **UNI-MOB-003** Android lifecycle, rotation and surface recreation.
- [ ] **UNI-MOB-004** Android touch, multitouch, sensors and controller.
- [ ] **UNI-MOB-005** Android storage permissions and audio focus.
- [ ] **UNI-MOB-006** Android Vulkan and GLES fallback.
- [ ] **UNI-MOB-007** Android thermal, battery and memory budgets.
- [ ] **UNI-MOB-008** Android low/mid/high hardware qualification.
- [ ] **UNI-MOB-009** HarmonyOS SDK and device access feasibility.
- [ ] **UNI-MOB-010** WebAssembly toolchain and browser lifecycle.
- [ ] **UNI-MOB-011** WebGPU asynchronous initialization and loss recovery.
- [ ] **UNI-MOB-012** WebGL shader and texture limits.
- [ ] **UNI-MOB-013** Browser input, audio activation and storage.
- [ ] **UNI-MOB-014** Web asset streaming and memory budgets.
- [ ] **UNI-MOB-015** Browser packaging and offline cache.
- [ ] **UNI-MOB-016** Chrome, Firefox and other supported browser test matrix.

## XR and immersive (12 tasks)

- [ ] **UNI-XR-001** OpenXR loader and runtime discovery.
- [ ] **UNI-XR-002** OpenXR instance/session lifecycle.
- [ ] **UNI-XR-003** Vulkan and D3D graphics bindings.
- [ ] **UNI-XR-004** Android standalone headset packaging.
- [ ] **UNI-XR-005** Stereo swapchains and per-eye rendering.
- [ ] **UNI-XR-006** Head and controller tracking.
- [ ] **UNI-XR-007** Action bindings and haptics.
- [ ] **UNI-XR-008** Reference spaces and recentering.
- [ ] **UNI-XR-009** Frame timing and predicted poses.
- [ ] **UNI-XR-010** Multiview and foveation capability gates.
- [ ] **UNI-XR-011** Comfort settings and accessibility.
- [ ] **UNI-XR-012** PC VR and standalone headset qualification.

## Device classes and runtime (16 tasks)

- [ ] **UNI-DEV-001** Windows desktop and laptop x64.
- [ ] **UNI-DEV-002** Windows ARM64 feasibility.
- [ ] **UNI-DEV-003** Linux desktop and laptop x64.
- [ ] **UNI-DEV-004** Linux ARM64 and single-board computers.
- [ ] **UNI-DEV-005** BSD desktop feasibility.
- [ ] **UNI-DEV-006** Steam Deck and Linux handheld controls.
- [ ] **UNI-DEV-007** Windows handheld controls and power profiles.
- [ ] **UNI-DEV-008** Android phones and tablets.
- [ ] **UNI-DEV-009** Android TV and game controllers.
- [ ] **UNI-DEV-010** Embedded kiosk and direct display.
- [ ] **UNI-DEV-011** Headless servers and cloud rendering.
- [ ] **UNI-DEV-012** Low-memory and integrated GPU profiles.
- [ ] **UNI-DEV-013** Legacy PC and retro hardware profiles.
- [ ] **UNI-DEV-014** RISC-V embedded feasibility.
- [ ] **UNI-DEV-015** Touch, keyboard, mouse, gamepad and accessibility mapping.
- [ ] **UNI-DEV-016** Portable save data and cross-device asset compatibility.

## Renderer portability (16 tasks)

- [ ] **UNI-REN-001** Tier 0 CPU reference and basic 2D.
- [ ] **UNI-REN-002** Tier 1 legacy fixed-function or minimal shader rendering.
- [ ] **UNI-REN-003** Tier 2 programmable forward lighting.
- [ ] **UNI-REN-004** Tier 3 modern compute and deferred rendering.
- [ ] **UNI-REN-005** Tier 4 advanced GPU-driven geometry and lighting.
- [ ] **UNI-REN-006** Black Mesh CPU fallback and conventional mesh path.
- [ ] **UNI-REN-007** Black Mesh compute and indirect feature gating.
- [ ] **UNI-REN-008** Black Horizon baked/forward fallback.
- [ ] **UNI-REN-009** Black Horizon advanced GI capability gating.
- [ ] **UNI-REN-010** Shader compilation and reflection across targets.
- [ ] **UNI-REN-011** Texture compression and transcoding by device.
- [ ] **UNI-REN-012** HDR and color-space negotiation.
- [ ] **UNI-REN-013** Depth, clip-space and coordinate convention tests.
- [ ] **UNI-REN-014** Frame graph barriers and queue portability.
- [ ] **UNI-REN-015** Deterministic visual reference captures.
- [ ] **UNI-REN-016** Asset pipeline platform variants.

## Qualification and release (18 tasks)

- [ ] **UNI-QA-001** Maintain Windows native renderer regression gates.
- [ ] **UNI-QA-002** Finish existing LNX-001–064 before claiming Linux parity.
- [ ] **UNI-QA-003** CI matrix for GCC Clang MSVC and cross toolchains.
- [ ] **UNI-QA-004** Software Vulkan and headless tests.
- [ ] **UNI-QA-005** Xvfb and Weston native surface tests.
- [ ] **UNI-QA-006** Android emulator and physical device tests.
- [ ] **UNI-QA-007** Browser automated smoke tests.
- [ ] **UNI-QA-008** Backend conformance and negative tests.
- [ ] **UNI-QA-009** GPU vendor and driver matrix.
- [ ] **UNI-QA-010** Legacy hardware or emulator evidence distinguished.
- [ ] **UNI-QA-011** Bounded thermal and performance checks.
- [ ] **UNI-QA-012** Sanitizers and resource leak checks.
- [ ] **UNI-QA-013** Packaging and install/uninstall checks.
- [ ] **UNI-QA-014** Dependency license and redistribution review.
- [ ] **UNI-QA-015** Reproducible build provenance and checksums.
- [ ] **UNI-QA-016** Document supported API/OS/device combinations.
- [ ] **UNI-QA-017** Require physical device evidence for hardware claims.
- [ ] **UNI-QA-018** Require explicit approval before public release.

## Inventory

221 new tracked tasks across 10 areas. Pre-FUT inventory: 1031 task entries (not unique implementation efforts; cross-track dependencies overlap).

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

### Sensei environment workflow: implementation research (2026-12-23)

[Source audit and Black Engine transfer plan](research/SENSEI_ENVIRONMENT_WORKFLOW_AUDIT_2026-12-23.md) records the pinned workflow, reference/camera/object-mask comparisons, scoped transactions, geometry and material gates, bounded review loops, editable kit contracts and future benchmark acceptance criteria. These are research targets, not shipped features; scene-interchange qualification remains independent. No external generation was run.

Related evidence · [Native import test history](BLACK_ASSET_PIPELINE_ROADMAP.md#native-importer-evidence) · [Native importer milestone](BLACK_ASSET_PIPELINE_ROADMAP.md#essential-native-import-milestone-complete-2026-12-22) · [Scene interchange reports by batch](../wiki/Scene-Interchange-Production-Gates.md#evidence-by-batch)
