# Black Engine — Universal Platform Roadmap

**Essential interchange Batch 8:** [Native Scene PBR animation and format fidelity](BLACK_ASSET_INTERCHANGE_BATCH_08.md) closes ordinary GPU-resident PBR/shadow rendering, 8-influence GLB/glTF/FBX skinning, FBX texture and blendshape support, quantization subset and OBJ/MTL normal maps. [Batch 9 production acceptance plan](BLACK_ASSET_INTERCHANGE_BATCH_09_PLAN.md) covers versioned cook/editor/runtime, broad asset coverage and platform qualification; remaining unsupported render modes are explicit.

**Essential interchange Batch 7:** [GPU-resident animation, state transitions, root motion and morphs](BLACK_ASSET_INTERCHANGE_BATCH_07.md). Native D3D12/Vulkan flat preview consumes GPU-deformed vertices directly; CPU fallback, 32-character checks and larger rigs are verified. Dedicated flat preview history; ordinary native PBR superseded by Batch 8 above.

**Essential interchange Batch 6:** [FBX rig, GPU compute skinning and native playback](BLACK_ASSET_INTERCHANGE_BATCH_06.md). D3D12/Vulkan native readbacks and CPU oracle parity verified; historical synchronous diagnostic path retained; superseded by resident preview above.

**Essential interchange Batch 5:** [GLB/glTF native skeletal CPU skinning](BLACK_ASSET_INTERCHANGE_BATCH_05.md) verifies four-influence vertex deformation, joint matrices and native Scene pose replacement against original Blender data. FBX skinning, morphs, runtime/GPU playback and full acceptance remain open.

**Project history:** [Founding dates, development phases and evidence](BLACK_ENGINE_HISTORY.md) · [288-commit historical ledger](BLACK_ENGINE_COMMIT_LEDGER_2026-12-22.md).

**Essential interchange Batch 3:** [Sparse accessors, normals/colors, material maps, FBX motion and JPEG](BLACK_ASSET_INTERCHANGE_BATCH_03.md). Full rigged animation, editable scene hierarchy, visual/cook qualification and remaining semantic features are still required.

**Essential interchange Batch 4:** [GLB/glTF native transform animation](BLACK_ASSET_INTERCHANGE_BATCH_04.md) supports LINEAR, STEP and CUBICSPLINE on immutable CPU node poses. Skinning, morphs, editable scene linkage and visual/cook qualification remain open.

**Essential interchange Batch 2:** [Multi-part static import, material libraries, evidence and full-coverage gates](BLACK_ASSET_INTERCHANGE_BATCH_02.md). Do not declare complete format support until all qualified feature gates are met.

**Essential interchange Batch 1:** [Supported CPU subset, CLI, validation and remaining gates](BLACK_ASSET_INTERCHANGE_BATCH_01.md). GLB/glTF, FBX and OBJ/MTL static ingestion verified; scene editing, cooked launch and visual/GPU parity are not claimed.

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

## Batch 9 asset runtime qualification (2026-12-22)

Native cooked .bchar static/animated assets, BSX v3 eight-influence storage, native Win32 character inspector, per-actor GPU residency lifecycle and licensed interchange corpus now have scoped acceptance evidence. The 11-asset offline Windows package passed 46/46 entry checks on RTX 4060 Vulkan/Direct3D 12 CPU/GPU paths; the identical cooked assets passed Linux CPU playback. Full format conformance, arbitrary source curves, full rig/mesh authoring, advanced animated render modes, clean-machine packaging and physical Linux graphics remain open. BAP-F001/F002/F003 are not marked fully complete. See [Batch 9 evidence](BLACK_ASSET_INTERCHANGE_BATCH_09.md).

## Batch 10: asset production qualification (2026-12-22)

Cooked .bchar v2 preserves supported native glTF curves exactly (v1 reader compatibility); FBX adds authored event/STEP boundary sampling and mixed rigid/skinned geometry. Core UV1 and shared OBJ/MTL material UV transforms expanded; native inspector now supports additive existing-bone TRS keys, numeric normalized vertex weights, clip transitions and persistent undo/redo. Static CRT, independent Fox GLB, dense 32-actor Scene PBR tests and source-independent offline archive verification were added. Windows and Linux CPU/headless suites are green; full specification coverage, rig/topology/paint-brush authoring, diverse clean retail GUI and physical Linux GPU remain unqualified. See [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md).

## Essential native import milestone: COMPLETE (2026-12-22)

Owner marked the five essential extensions complete for their **verified native importer/runtime profile** after Batch 10. BAP-F001, F002 and F003 are closed at this milestone (three grouped roadmap entries, five unique file extensions); not a certification of every vendor extension or production-ready engine as a whole.

| Extension | Native scope | Milestone |
| --- | --- | --- |
| `.glb` | Binary glTF static meshes, materials, rig/morph animation and native curves | Complete |
| `.gltf` | JSON glTF and supported dependencies, same declared native rig/material profile | Complete |
| `.fbx` | Supported native binary/ASCII rigid and skeletal assets, textures, morphs, event-aware cooked animation | Complete |
| `.obj` | Native polygon mesh, UV/normal/tangent and material partitions | Complete |
| `.mtl` | Native supported material definitions, image maps, shared planar UV transforms | Complete |

Evidence: [Batch 10](BLACK_ASSET_INTERCHANGE_BATCH_10.md), 58/58 fresh-package checks, 18/18 native tests, 33/33 CPU on each OS, 13 cooked assets, [Windows CI](https://github.com/kiacoder/black-engine/actions/runs/51086097327) and [Linux CI](https://github.com/kiacoder/black-engine/actions/runs/51086097533) both green on `65197e3`. Windows native Vulkan/D3D12 ordinary PBR CPU/GPU; Linux portable CPU/headless. Full-format conformance, unsupported advanced material/FBX/OBJ semantics, clean retail GUI and physical Linux GPU remain separately tracked. BAP-F095 and F098 are broader material coverage tasks and stay open; the supported MTL/glTF material importer itself is included in this completed milestone.

## Native interchange lessons and reusable qualification (2026-12-22)

GLB, glTF, FBX, OBJ and MTL are complete at the owner-approved native importer milestone. Ten batches established the validated CPU reference, native GPU residency and ordinary Scene PBR shadow parity, .bchar v2 native glTF curves / FBX event-aware sampling, versioned storage, real Win32 bone-key/weight editability and a verified source-free package. Batch 10 passed 58/58 Windows archive entry checks, 18/18 native tests, 33/33 CPU cases on each OS, and both hosted CI workflows. Full-spec semantics, independent clean retail GUI and physical Linux graphics remain open.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Scene interchange geometry cache Batch 1 (2026-12-22)

BAP-F004 OpenUSD (.usd/.usda/.usdc/.usdz) has a working explicit pinned SDK bridge, F005 Blender (.blend) a trusted-local pinned Blender GLB-to-native cook bridge, and F006 Alembic (.abc) a working optional native C++ Ogawa SDK importer including changing topology. Shared .bgcache exact authored sample/previous-sample hold runtime, source-free Windows and Linux CPU packages; actual native Windows Vulkan and D3D12 ordinary PBR captures. Windows 18/18 fresh-package entry checks and Linux 5/5 passed locally. Full-format, Linux host Blender, native Linux graphical and production isolation/large streaming gates remain open; the three roadmap rows stay unchecked. [Technical evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_01.md).

## Scene interchange Batch 2 (2026-12-22)

Batch 2 verified confined USD layer composition and multi-member layer-only USDZ; packed PBR and multi-object/mixed rigid+skin Blender conversion; native Alembic concave planar polygon/animated face-set partitions and one-open sequential cooking; explicit topology-compatible cache interpolation. Windows and WSL 36/36 selected engine regressions each, Windows 26/26 and Linux CPU 7/7 fresh-package checks; native Windows Vulkan/D3D12 proofs. All three format production rows remain open: rich source semantics, Linux authoring/graphics, isolation, large streaming and final CI gates. [Batch 2 detailed evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_02.md). [Production acceptance matrix](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## Scene interchange Batch 3 (2026-12-22)

Batch 3 verifies bounded USD PreviewSurface PBR textures and layer+image USDZ bundles, eager local payloads with authored offset clocks, independent public and actual Blender-exported sources, and native material oracle. Windows/WSL 36/36 engine regressions each; Windows 39/39 and Linux CPU 10/10 fresh-package checks; USD versus independent glTF native rendered images differ only one RGB intensity in 11/614400 pixels. BAP-F004 remains open for broader semantics, editor, SDK/native route and security; .blend/Alembic rows remain open. [Batch 3 report](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_03.md). [Production acceptance matrix](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## Scene interchange Batch 4 (2026-12-22)

Batch 4 qualifies the exact Blender 5.2.2 host on both Windows and WSL Linux, explicitly opted-in seekable Zstd source containers, bounded evaluated Mirror/Array/Triangulate geometry and independently animated rig palettes. It retains source-free native playback and exact Blender/engine validation. BAP-F005 remains open for broader semantics, version matrix, dependency isolation and editor/reimport qualification. [Detailed Batch 4 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_04.md).

## Blender 5.3 stable qualification (2026-12-22)

Blender 5.3.0 stable (build 02f0899d78e3) and existing pinned 5.2.2 LTS now have verified Windows and WSL source-to-cooked mesh/rig/PBR/modifier profiles. Explicit backward support: 5.2.45 source on 5.3.0. 5.3.31 source on 5.2.2 refuses; no silent downgrade. All eight real 5.3 sources yield byte-identical native assets across OS. Other versions, pointcloud/Gaussian splats, arbitrary modifiers, NLA, shapes and hostile-file processing remain open. [Release and test evidence](BLACK_ASSET_SCENE_INTERCHANGE_BLENDER_53.md).

## Scene interchange Batch 5 (2026-12-22)

Batch 5 verifies native Alembic animated inherited visibility and independent property clocks, explicit v2 mixed empty/visible frames, bounded disk-range streaming with single encoded-frame cache, actual Blender 5.3 issued-archive numeric oracle, and source-free Windows Vulkan/D3D12 and WSL CPU. In a 64 MiB archive peak process memory fell about 89.6% Windows/82.4% Linux with identical eager playback. Fresh package 73/73 Windows and 23/23 Linux CPU. Blender hidden-frame export timing discrepancy is documented, not silently corrected. All three production rows remain open. [Detailed Batch 5 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_05.md).

## Scene interchange Batch 6 (2026-12-22)

Batch 6 adds bounded worker launch/cancellation, strict Linux isolation for self-contained USD and native Alembic, explicitly refused unsupported strict routes, upgraded Pillow 13.0.0, libjpeg-turbo 3.2.2 and Alembic 1.8.13, malformed-file and exact cooked replay verification. Blender 5.2.2/5.3.0 remains verified in trusted authoring mode; actual strict Blender background startup is not qualified. The Windows worker is not an OS filesystem/network sandbox. All three production rows stay open for security/platform, semantic coverage, reimport and final release gates. [Batch 6 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_06.md).

## Scene interchange Batch 7 (2026-12-23)

Batch 7 adds the editor-facing scene asset registry with stable UUID, content-addressed cooked revisions, source/dependency/tool provenance, stale detection, bounded transactional reimport and rollback, cooperative cancellation and revision-bound character overlay namespaces. Twelve unit checks and seven real workflow scenarios per Windows/WSL passed, including strict-positive WSL USDZ/Alembic and intentional Windows strict refusals. Native Vulkan editor handoff restored all three original images bit-for-bit after source removal. All three format production rows remain open for full final qualification, broader semantics, host security, complete GUI and physical Linux graphics. [Batch 7 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_07.md).

## Scene interchange Batch 8 (2026-12-23)

Batch 8 final planned qualification verifies an independently authored Blender DCC workload (36 parts, 33,152 triangles) through all six source extensions, three repeat cooks per OS, exact cross-platform asset hashes, exact 36 per-authored-path USD mesh/material payloads, strict WSL closed USDZ/native ABC, and 19-asset fresh packages (86/86 Windows, 28/28 WSL Linux CPU). Six public USD cases include four intentional unsupported refusals; two genuine upstream Alembic HDF5 archives refuse. Bounded trusted workflows are qualified, but all three production rows remain open because broader semantics, full host isolation, GUI, p99/physical Linux GPU and exact-revision hosted gates remain. Do not equate finishing planned batches with full production ready. [Batch 8 qualification](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_08.md).

## Scene interchange Batch 9 (2026-12-23)

Batch 9 adds explicit USD Skel classicLinear animation baking through pinned 26.11 SDK into native source-free geometry caches. Genuine RiggedSimple (50 authored poses) and RiggedFigure (2 authored, 31 resampled poses) pass independent position/normal oracles on Windows and WSL including strict Linux with exact cooked hashes; two-root local composition, source-free registry rollback and actual native Vulkan/D3D12 render verified. Default unsupported rig refusal remains. This is a baked animation lane, not native editable USD joints or arbitrary UsdSkel. Full production rows stay open. [Batch 9 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_09.md).

## Scene interchange Batch 10 (2026-12-23)

Batch 10 implements a separate explicit OpenUSD native editable classicLinear rig route through the pinned SDK into GLB joint hierarchy/TRS/4-8 influence skinning and native .bchar. Genuine public rigs, Z-up centimeters, eight influences and independent palettes pass native deformation oracles on Windows and WSL bounded/strict; actual Vulkan/D3D12 GPU skinning and Win32 bone/weight editing, save/reopen, registry reimport/rollback pass. Native blended-affine normal policy intentionally differs from SDK-weighted normals and is documented; physical Linux GPU, broad source semantics, strict Windows and full editor/release qualification remain open. Blender/Alembic scope is unchanged; BAP-F004/F005/F006 remain unchecked. [Batch 10 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_10.md).

## Scene interchange Batch 11 (2026-12-23)

Batch 11 closes the bounded editable USD source-normal convention gap with weighted individual joint inverse transposes in C++ CPU, Vulkan/D3D12 compute and resident PBR, serialized in backward-compatible .bchar v3; ordinary assets still write v2. Native dense/sparse UsdSkel blend shapes and animated weights are retained, independently checked against the actual USD SDK across six cases and 214 time evaluations per Windows/WSL route. 36/36 selected CPU regressions each OS; 12 native render runs and both Win32 inspector paths pass. Full source semantics, strict Windows, physical Linux graphics and release gates remain open; Blender/Alembic scope unchanged. BAP-F004/F005/F006 remain unchecked. [Batch 11 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_11.md).

## Scene interchange Batch 12 (2026-12-23)

Batch 12 qualifies mapped USD mesh-local palettes, reordered sparse animation joints with rest fallback, corrective inbetween native morph tracks, and actual USD binary16 scale interpolation in .bchar v4 (v1-v3 readers remain compatible). Real 20-joint/19-mesh-joint/4-animated-joint and six-morph test; 239 time evaluations per Windows/WSL route, 36/36 selected CPU regressions each OS and 12 real native render runs plus both Win32 inspector proofs. Source logical shape editing, broader USD/Blender/Alembic semantics and platform/security/release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 12 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_12.md).

## Scene interchange Batch 13 (2026-12-23)

Batch 13 qualifies native OpenUSD morph-only assets without a synthetic source skeleton, and mixed skeletal, morph and rigid animation in one cooked scene. Canonical independently sampled translation, orientation and scale tracks retain parent-child hierarchy; dense, sparse and corrective in-between morphs use the native runtime. Three independent routes evaluated 435 source/runtime sample times, Windows and WSL CPU suites passed 36/36 each, and 18 physical Windows GPU/CPU render runs plus four actual inspector edit/reset/undo proofs passed. All F004-F006 production gates remain open; no full specification or physical Linux GPU claim. [Batch 13 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_13.md).

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

### Sensei environment workflow: implementation research (2026-12-23)

[Source audit and Black Engine transfer plan](research/SENSEI_ENVIRONMENT_WORKFLOW_AUDIT_2026-12-23.md) records the pinned workflow, reference/camera/object-mask comparisons, scoped transactions, geometry and material gates, bounded review loops, editable kit contracts and future benchmark acceptance criteria. These are research targets, not shipped features; scene-interchange qualification remains independent. No external generation was run.

## Scene interchange Batch 14 (2026-12-23)

Batch 14 preserves original named USD logical morph drivers and nonzero primary/in-between knots in GLB metadata and backward-readable .bchar v5. Native Win32 inspector edits one logical scalar, resolves the correct signed adjacent knot coefficients, leaves other drivers unchanged, and verifies exact edit/clear/Undo pixel restoration on Vulkan and Direct3D 12. Three Windows/WSL routes passed 63 independent edit comparisons (maximum error 4.68428e-7), 435 original animation samples and registry checks; four native GPU editor runs passed. Older v2/v4 assets reopened; ordinary glTF/FBX direct morph edits unchanged. This supersedes the logical-overlay gap in Batch 13; cross-node/partition synchronization, source curve reauthoring, mapped baked/native parity, broader format semantics, strict Windows, physical Linux hardware GPU and clean release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 14 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_14.md).

## Scene interchange Batch 15 (2026-12-23)

Batch 15 extends the explicit baked USD route to reordered sparse joint mappings, dense/sparse morph targets, signed corrective inbetweens, morph-only and mixed animated scenes. Shared SDK shape validation and original authored knot-event timing preserve parity. Windows trusted and WSL strict each pass 91 baked samples across five independent fixtures, 5 explicit-time snapshots, 5 source-free caches and all five byte-identical cross-platform cache hashes; maximum native/baked position difference 2.93031e-06 m. Four physical Windows GPU cache-render runs yield 12 distinct temporal checkpoints. This closes bounded mapped baked/native parity, not full production qualification. Cross-partition synchronized editor changes, broader source semantics, strict Windows, physical Linux graphics and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 15 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_15.md).

## Scene interchange Batch 16 (2026-12-23)

Batch 16 retains one native GLB node/mesh and logical weights channel per actual USD morph source mesh across multiple material primitives, not one override per subset. Source path groups preserve separate materials, skin/rigid binding and independent same-name drivers. Windows and strict WSL each pass 55 native pose checks, 14 signed edits, 31 baked/native checks and 212 shared source seam vertices with zero printed positional gaps; both cases have byte-identical GLB/character/cache packages across platforms. Four actual Vulkan/D3D12 resident GPU edit/reset/Undo proofs pass with visible changes in all three material colors. This closes bounded partition synchronization, not full production readiness. General transform/shader/composition, source authoring, host security, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 16 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_16.md).

## Scene interchange Batch 17 (2026-12-23)

Batch 17 preserves bounded USD rigid/morph animated xform stacks through native exact operation chains: animated paired pivots, vector/axis TRS, orient inverses, all six Euler orders and multi-turn rotation subdivision, static affine shear and reset hierarchy inheritance. Windows and strict WSL each pass 1664 independent source/native matrix comparisons, 104 native pose checks, 14 logical edits and 32 baked/native samples, with max matrix scalar error 9.2194e-07; both GLB/character/cache outputs byte-identical. Eight physical Windows Vulkan/D3D12 readback and resident editor runs pass, max CPU/GPU component difference 1.19209e-07; six prior fixtures per OS preserve exact artifact hashes. Animated skinned ancestry and nonrepresentable animated matrix/inverse scale remain outside the bounded native lane, and full production gates stay open. BAP-F004/F005/F006 remain unchecked. [Batch 17 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_17.md).

## Scene interchange Batch 18 (2026-12-23)

Batch 18 qualifies animated USD skeleton-root ancestry and nonidentity geometry bind in the bounded classicLinear native lane: skeleton world moves once, reset and shared carrier preserve independent palettes, mapped sparse/eight-weight rig animation, constant-influence mesh, linked material morphs and rigid siblings. Windows and strict WSL each pass 7540 source/native joint/world matrix comparisons, 298 native pose samples, 21 logical edits, 142 baked/native checks and 194880 exact cache-to-baked-GLB triangle corners. All three native GLB/character outputs match across OSes; two baked cache hashes differ but exhaustive decoded max position difference is 2.63418e-09 m with exact topology/materials. Twelve real Vulkan/D3D12 GPU runs pass with maximum CPU/GPU component difference 2.38419e-07. This closes bounded moving skeletal ancestry, not full production readiness. Inherited binding, face-varying normals, DQS, source semantics, strict Windows, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 18 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_18.md).

## Scene interchange Batch 19 (2026-12-23)

Batch 19 qualifies inherited USD classicLinear skeleton/animation relationships and authored face-varying normals, including indexed normal primvars, shared-point hard edges, sparse mapped palettes, nonidentity skin bind, signed logical morph changes, and reversed winding. Across Windows and strict WSL, 112 native pose samples, 24 edits, 114,240 native triangle corners, 64 baked samples and 53,760 exact decoded cache/GLB corners pass; 48 transactional rejection cases. Eight actual native Vulkan/D3D12 runs pass (max CPU/GPU component error 2.38419e-07). Direct and inherited binding GLBs match; native cross-platform bytes match. This closes the bounded relationship and hard-normal gate, not universal format support; broader skin/animation inheritance, DQS, independent corpus, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 19 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_19.md).

## Scene interchange Batch 20 (2026-12-23)

Batch 20 qualifies inherited USD classicLinear joint palettes, indices, weights, affine geometry binds and skinning method, including split providers, shared constant influence rows, local overrides, preserved hard-edge normals and mapped eight-weight rigs. Windows and strict WSL pass 40 inherited owner checks, 1528 authored point influence rows, 112 native pose samples, 24 edits, 116,688 native triangle corners, 64 baked samples and 54,912 exact decoded cache/GLB corners. 80 transactional rejection cases and eight actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07); direct-to-inherited registry reimport retains cooked hash and overlay but records distinct source revisions, failed reimport retains active, rollback plays source-free. This closes the bounded skin attribute gate, not universal format support; indexed influences, DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 20 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_20.md).

## Scene interchange Batch 21 (2026-12-23)

Batch 21 qualifies indexed USD classicLinear joint-index/weight row primvars and inherited morph-only animation, including independent inherited tables, shared constant influences, mixed indexed/unindexed streams, nearest override and independent logical morph controls. Windows and strict WSL pass 28 indexed attribute accesses, 3718 authored row indices, 12 morph-only animation target checks, 246 native pose samples, 108 edits, 241,848 native corners, 150 baked samples and 102,744 exact decoded cache/GLB corners. 116 transactional rejection cases and sixteen actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07). Direct/expanded-to-indexed/inherited registry reimport retains cooked hash/overlay while recording distinct source revisions; invalid index reimport and source-free rollback pass. This closes the bounded indexed influence/morph-only gate, not universal format support; DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 21 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_21.md).

## Scene interchange Batch 22 (2026-12-23)

Batch 22 qualifies native rigid DQS (CPU, actual Vulkan/D3D12 GPU plus resident PBR) and explicit positive-affine SDK DQS baked caches, with per-mesh policy and version-6 cooked assets; prior LBS bytes preserved. Deterministic heaviest-joint hemisphere sign masks resolve near-180-degree GPU precision ambiguity. Across Windows and strict WSL 102 native poses, 12 signed edits, 8,208 native corners and 6,048 exact cache/GLB corners pass; 24 malformed inputs reject. Six native and four baked GPU rendering runs pass; max CPU/GPU component error 2.68221e-07. Cross-platform numeric equivalence verified rather than byte identity. Native nonrigid DQS and broader production gates still open; use explicit SDK bake for nonrigid DQS. [Batch 22 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_22.md).


## Scene interchange Batch 23 (2026-12-23)

Bounded static USD texture-coordinate graphs and material-specific UV charts are implemented and qualified: up to eight chained transforms and eight named charts across partitions, one effective chart/transform per native material part, positive-axis-aligned normal-map scale/translation. 24 real four-container imports across Windows/WSL, 18 malformed refusals, 24 tangent checks, 10 legacy regression passes, 12 native Vulkan/D3D12 renders with six graph/control pairs and six cross-backend pairs all pixel-identical; maximum UV error 2.9496e-8. Strict WSL self-contained USDZ qualified; arbitrary shader networks, animated/per-map UVs, physical Linux GPU and final full-format production gates remain open. See [Batch 23 report](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_23.md) and [proof](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch23-results.json).


## Scene interchange Batch 24 (2026-12-23)

Blender 5.2.2 and 5.3.0 trusted-authoring bridge now converts bounded named relative shape-key animation into native editable .bchar, standalone or mixed with skeletal animation. 68 actual Windows/WSL host checks, exact cross-host native asset bytes, maximum source geometry error 1.491e-7 m, 8 actual native Vulkan/D3D12 runs with 5.96046e-8 CPU/GPU error and exact morph undo pixels. Legacy Blender checks passed. Static/absolute/masked/muted/nonlinear shapes, drivers/NLA, tangent-space normal maps and hostile input remain refused. [Detailed Batch 24 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_24.md).

## Scene interchange Batch 25 (2026-12-23)

Pinned native Ogawa Alembic SDK now expands bounded archive-local acyclic mesh/hierarchy instances with use-site transforms, inherited visibility, distinct part/face-set paths and reflected winding. Actual Windows MSVC + strict WSL native cook, independent exact decoded-cache oracle, identical 1,635-byte cache, old malformed corpus unchanged, 2 source-free Vulkan/D3D12 streams with exact paired frame hashes. Missing/cyclic/expanding targets refuse. Not hardware instancing or general nontriangle schema support. [Detailed Batch 25 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_25.md). BAP-F004/F005/F006 remain open pending final release gates.

## Scene interchange Batch 26 (2026-12-23)

Corrected a full Windows renderer link regression by making the renderer own its DQS deformation library dependency. The full Windows CI-equivalent build and 40/40 smoke tests, full Ubuntu WSL CPU build and 42/42 tests, static-CRT audit, 13 source-free headless assets and package/corpus checks pass locally. Strict Linux worker monitoring now continues after stdout/stderr close until process exit; pre-fix regression reproduced, 9/9 isolation tests on each Ubuntu/Kali WSL, actual pinned USD supervisor and Alembic visibility tests passed. Windows strict mode still refuses; periodic staged-output cap is not a disk quota. Exact new hosted CI and broader production gates remain open. [Detailed Batch 26 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_26.md).

## Scene interchange Batch 27 (2026-12-23)

Fresh, manifest-verified ZIP release candidates cover 30 native cooked assets, retaining the 19-asset prior corpus and adding 11 recent DQS, indexed morph, material-UV, Blender shape-key and Alembic instance assets. Every asset is tested by the corrected inventory-driven verifier; same-stem cache/character launchers now have unique names. 131/131 Windows checks (including real Vulkan and D3D12 playback) and 44/44 Ubuntu WSL CPU checks pass. Both .bchar and .bgcache corruption are refused; 27/30 cross-platform cooked hashes match, with the three prior DQS numeric-equivalent but nonidentical outputs retained explicitly. Packages are source-free, not a clean independent physical hardware deployment. Full production gates remain open for strict Windows/Blender source isolation, breadth of unsupported source semantics, physical Linux graphics, independent clean-machine/performance qualification and upcoming exact-revision hosted CI. [Detailed Batch 27 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_27.md).

## Scene interchange Batches 28–29 (2026-12-23)

Real native cache and character latency profiling adds bounded 100–2000 iteration modes, 30 warmup frames, measured CPU stage/pose/render/deform wall times and serial-matched renderer GPU Frame-scope p50/p99/max. Fixed missed GPU samples by draining every completed timestamp, requiring exact sample coverage; separates retained static playback from explicitly forced restaging. 31/31 Windows and 11/11 WSL functional qualification, 20 total 180-frame Windows native Vulkan/D3D12 timing runs with complete 3,600 GPU observations, plus 4 post-hardening native 100-frame checks and 42/42 matching prior capture images. Warehouse Blender resident GPU skin CPU-wall p50 0.779 ms Vulkan / 0.572 ms D3D12 versus CPU skin 10.592 / 10.556 ms. G-05 gains bounded real timing evidence, not displayed FPS, peak process memory or broad target budgets. Batch 26–27 exact hosted CI all green; BAP-F004/F005/F006 remain open for broader semantics, real isolation, independent clean machine and physical Linux graphics. [Batch 28](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_28.md) | [Batch 29](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_29.md).
