# Black Engine — Full Linux Platform Roadmap

**Animation milestone:** [Batch 8](BLACK_ASSET_INTERCHANGE_BATCH_08.md) adds ordinary native Scene PBR GPU skeletal/morph animation, eight influences and import fidelity. Windows D3D12/Vulkan hardware and portable Linux CPU verified; physical Linux GPU, advanced rendering modes and cooked/editor runtime remain [Batch 9 gates](BLACK_ASSET_INTERCHANGE_BATCH_09_PLAN.md).

## Future systems and discoveries — 2026-12-16

The [future systems roadmap](BLACK_ENGINE_FUTURE_SYSTEMS_ROADMAP.md) records the console-hosted editor, Black Studio VR, Black Compute CPU/server workers, Black Live cross-device collaboration and Black Device Simulator. Adds 140 open FUT tasks across five areas. Total roadmap inventory: 1,171 entries (746 historical + 64 LNX + 221 UNI + 140 FUT), with overlapping dependencies. No mandatory hardware purchases; Apple deferred; console/VR claims require real-device evidence and authorized access. First preserve Windows and finish Linux presentation; prototype bounded CPU build workers and shared editor contracts. Server capacity is unverified; no deployment or release authorized by this document.

## Universal platform expansion — 2026-12-16

The [universal platform roadmap](BLACK_ENGINE_UNIVERSAL_ROADMAP.md) adds 221 UNI tasks across 10 areas, covering all 54 selected technologies, PC/mobile/web/XR/handheld/console/embedded targets and capability-tiered rendering. Apple targets are deferred indefinitely (no Mac/iPhone development or paid Apple requirements); proprietary console work requires legitimate SDK and hardware access. Pre-FUT inventory: 1,031 task entries (746 historical + 64 LNX + 221 UNI; overlapping dependencies are not independent implementation claims). Continue Linux presentation and Windows regression first, then Android/web and modern backend parity. No new release or support claim.

**Initiated:** 2026-12-16
**Status:** Standalone native X11 and Wayland Vulkan probes cleared, read back and presented three bounded frames per probe on the [software-only Lavapipe branch CI](https://github.com/kiacoder/black-engine/actions/runs/49782440783). Full Linux renderer integration, physical hardware testing and shipping remain open.
**Authority:** [master roadmap](BLACK_ENGINE_MASTER_ROADMAP.md), [active queue](NEXT.md), [current platform guide](PLATFORM_BUILD.md), [verified Linux capability/status matrix](BLACK_ENGINE_LINUX_CAPABILITY_STATUS.md).
**Scope:** Native Linux desktop with Vulkan, Wayland and X11/XWayland, preserving Windows support and existing renderer validation. No Electron, Wine or Windows API emulation as the shipped Linux engine.

## Why this is a distinct platform track

Black Engine's native executable and Vulkan backend are presently Win32-specific (Win32 window/surface, Windows Vulkan loader, Windows API environment, file access and diagnostics). The CMake Linux path is currently CPU-only; portable header discovery is not proof of Linux renderer support. This program is a new roadmap track, **LNX-001 through LNX-064 (64 tracked tasks)**, additional to the 746 tasks already counted in the 2026-12-08 master snapshot. A working Linux build, Vulkan window, validated frame and distributable game are progressively stronger claims: document them separately.

### Target and policy

- **Primary:** modern Linux x86_64, Vulkan 1.2+ capable GPU and current drivers, native Wayland and X11 desktops; XWayland as a compatibility route, not a substitute for native Wayland.
- **Toolchains:** GCC and Clang, CMake 3.25+, C++23; debug/release and sanitizers. Optional future aarch64 pending hardware/CI evidence.
- **Independence:** reusable first-party OS/platform interfaces; third-party dependencies and licensing must be explicitly reviewed and documented, not introduced silently. Keep the existing Windows app operational.
- **Compatibility:** explicit runtime feature detection, accurate error reporting and graceful fallback; no invented performance or parity claims.
- **Safety:** short bounded GPU tests, temperature/driver checks and recoverable timeouts; do not stress-test overheated laptops without user consent.

## Native Linux WSI smoke milestone — 2026-12-16

[GitHub Actions run 49773348849](https://github.com/kiacoder/black-engine/actions/runs/49773348849), pinned to commit `51e2de649dab40d7fca110ad6a3ad2102fdbba31`, completed successfully on **Ubuntu 24.04 GCC and Clang**. Each job compiled the Xlib and Wayland/xdg-shell probe executables, passed **9/9 CTest tests**, discovered one Vulkan physical device, ran the **X11 Xvfb single-frame clear-and-present probe successfully**, and ran the **Wayland Weston headless xdg-shell configure and single-frame clear-and-present probe successfully**. GCC job `153337464549`, Clang job `153337465131`. Vulkan was supplied by available Mesa software drivers; this is not evidence of real GPU hardware or screenshot/readback color correctness. No Vulkan validation-layer result was recorded in this run. Later [CI run 49774151250](https://github.com/kiacoder/black-engine/actions/runs/49774151250) activated requested Khronos validation for both probes and reported no captured VUID/Validation Error, with 9/9 CPU tests per compiler. [CI run 49775099338](https://github.com/kiacoder/black-engine/actions/runs/49775099338), pinned to `51560cde85f0ad7ba2e627fba64a866045908555`, strengthened this: **GCC and Clang both built and passed X11 + Wayland single-frame presentation, with a coherent 1x1 swapchain transfer-source readback of RGBA=(20,61,115,255) in all four WSI/compiler combinations**. Pixel checks are now mandatory CI gates; real hardware and full engine validation remain open. The later [software-pinned Lavapipe CI run 49776194933](https://github.com/kiacoder/black-engine/actions/runs/49776194933) passed GCC/Clang, 9/9 CPU tests per compiler, four exact X11/Wayland pixel readbacks, and explicit Khronos validation-layer insertion assertions while forcing the installed software ICD `/usr/share/vulkan/icd.d/lvp_icd.json`. This still is not production renderer or physical-hardware qualification.

Both probes are **standalone platform smoke programs**, not Black Engine's production renderer; the root non-Windows build still only exposes CPU research libraries plus optional probes. Full renderer integration, live input/window loop, resize/recreate handling, compositor matrix, real hardware, cache/shader/asset paths, visual verification, and release packaging remain open. Linux task checkboxes retain full original acceptance criteria, so partial WSI probe implementation does not mark them complete.

## Verified checkpoint — 2026-12-16

LNX-001/002 complete: [failed run](https://github.com/kiacoder/black-engine/actions/runs/49596509502) showed GCC rejecting the unqualified Api return type in IDevice; system Vulkan discovery succeeded. Qualified return type without changing interface. [Passing Ubuntu run](https://github.com/kiacoder/black-engine/actions/runs/49735668516): GCC 13.3, system headers /usr/include, all five CPU tests passed. LNX-003 verified: strict Clang and GCC matrices both passed [Actions run](https://github.com/kiacoder/black-engine/actions/runs/49738255743), following a GCC misleading-indentation fix. The first typed platform contract, portable environment/clock helpers and CPU contract test are committed (LNX-009/011 partial); [GCC and Clang both pass all six tests](https://github.com/kiacoder/black-engine/actions/runs/49739565986); the new platform test also passes on Windows MSVC Release locally. LNX-009/011 remain partial. LNX-010 console probe verified; Vulkan instance/device discovery passed on GCC and Clang (run 49742572786), X11 surface probe passed (run 49743170277). Wayland surface probe committed, qualification pending. These are standalone probes, not full runtime parity. Full Windows renderer regression for this branch still pending. No native graphics claim.

## Phase 0 — Baseline and CI (P0)

- [x] **LNX-001** Reproduce and diagnose failed Ubuntu 24.04 Linux CPU/Vulkan-discovery GitHub Actions run; retain actionable logs.
- [x] **LNX-002** Repair portable CPU-only Linux CI; pass all five research test targets on Ubuntu with system Vulkan headers.
- [x] **LNX-003** Add Clang build and warnings-as-errors configuration for Linux CPU portable subset; fix portability warnings.
- [ ] **LNX-004** Define Linux distro/compiler/driver/WSI support matrix, hardware inventory and test ownership.
- [ ] **LNX-005** Add reproducible CI container/dependency setup and cache discipline; pin action versions and record packages.
- [ ] **LNX-006** Establish Windows CI nonregression and baseline smoke checks before platform refactors.
- [ ] **LNX-007** Add platform capability report and release status table (built / starts / draws / tested / shipped) to documentation.
- [ ] **LNX-008** Audit Win32-only APIs, exported headers, build assumptions, runtime resource paths and bundled shader dependencies.

**Gate P0:** Linux CPU research tests green on clean runners; Windows baseline remains green; evidence paths recorded. No claim of Linux graphics yet.

## Phase 1 — Core OS and build system (P0/P1)

- [ ] **LNX-009** Specify first-party platform contracts for app lifecycle, native window handles, events, input, display and clocks.
- [ ] **LNX-010** Split platform-neutral application loop from Win32 `wWinMain` launcher; create Linux `main`.
- [ ] **LNX-011** Port monotonic clock, pacing, sleeping, thread/process helpers and environment variables to Linux/POSIX.
- [ ] **LNX-012** Port file IO, UTF-8 paths, directory creation, mappings and streamable BSX asset reads without Windows handles.
- [ ] **LNX-013** Split diagnostics into portable GPU/engine metrics and OS-specific /proc or equivalent implementations.
- [ ] **LNX-014** Remove Win32 types from common RHI and renderer public headers; use typed opaque platform descriptors.
- [ ] **LNX-015** Isolate Win32/Direct3D/OpenGL build inputs behind platform gates; Linux builds only supported native backends.
- [ ] **LNX-016** Introduce `BLACK_ENGINE_PLATFORM_LINUX` and graphics build options, explicit mutual exclusions and sane defaults.
- [ ] **LNX-017** Replace hard-coded Windows paths/SDK assumptions with portable CMake system discovery; enable C++23 GCC/Clang.
- [ ] **LNX-018** Define reproducible resource lookup for local development, installed bundles and portable archives.
- [ ] **LNX-019** Add lifecycle/input/window abstraction unit tests independent of Vulkan.
- [ ] **LNX-020** Validate portable CPU library/asset loaders under ASan/UBSan and Linux file/permission edge cases.

**Gate P1:** Linux native executable links without Win32 APIs, runs a headless self-check and exits cleanly; Windows app still functions.

## Phase 2 — Vulkan initialization and WSI (P0/P1)

- [ ] **LNX-021** Implement Linux Vulkan loader via `dlopen`/`dlsym` or reviewed system loader abstraction; avoid `vulkan-1.dll`.
- [ ] **LNX-022** Refactor instance/device creation for platform-neutral and optional WSI instance extensions.
- [ ] **LNX-023** Implement X11/XCB or Xlib native window lifecycle and Vulkan surface creation.
- [ ] **LNX-024** Implement native Wayland display connection, `xdg-shell` toplevel configure/ack/close lifecycle.
- [ ] **LNX-025** Implement `VK_KHR_wayland_surface` integration, mandatory extension checks and compositor error diagnostics.
- [ ] **LNX-026** Choose WSI at runtime: explicit Wayland/X11 override, sensible session detection and transparent fallback policy.
- [ ] **LNX-027** Select presentation-capable queue family and surface capabilities for each WSI path.
- [ ] **LNX-028** Negotiate swapchain color formats/color spaces (notably BGRA vs RGBA) and align pipeline/present/blit behavior.
- [ ] **LNX-029** Implement robust image acquisition, fencing, resize, minimized/zero-size handling and out-of-date/suboptimal recreation.
- [ ] **LNX-030** Implement present modes, frame pacing, HiDPI scale, logical vs pixel resolution and monitor changes.
- [ ] **LNX-031** Handle Vulkan layer/driver selection, missing ICDs, optional extensions and device-loss recovery gracefully.
- [ ] **LNX-032** Port Vulkan pipeline cache and file persistence with portable paths and strict cache invalidation.
- [ ] **LNX-033** Validate shader/SPIR-V discovery, compiler artifact sync and launch-from-arbitrary-directory behavior.
- [ ] **LNX-034** Add deterministic Vulkan triangle and clear-color render/swapchain readback on X11 and Wayland.

**Gate P2:** Direct Linux Vulkan app shows a verified frame on actual X11 and native Wayland sessions, handles resize/close, has zero validation errors in exercised paths and leaves no hidden Win32 dependency. XWayland results are tracked separately.

## Phase 3 — Desktop usability (P1)

- [ ] **LNX-035** Map keyboard keys, modifiers, key repeat and text input with correct locale/layout behavior.
- [ ] **LNX-036** Add relative-pointer/mouse motion, pointer lock and raw-like camera input using valid compositor protocols.
- [ ] **LNX-037** Implement cursor visibility, focus/capture behavior and input release on window deactivation.
- [ ] **LNX-038** Add gamepad enumeration/input, hotplug and mappings with explicit Linux API choice.
- [ ] **LNX-039** Add clipboard, file dialogs, drag-and-drop and optional desktop portal integration behind feature contracts.
- [ ] **LNX-040** Add fullscreen, maximize, minimize, window decorations and DPI-aware layout across WMs/compositors.
- [ ] **LNX-041** Document Wayland policy: no arbitrary global window repositioning; transparent windows only as allowed by compositor; no bypass of desktop security.
- [ ] **LNX-042** Test GNOME, KDE, wlroots family and X11 WMs; list compositor-specific unsupported features honestly.
- [ ] **LNX-043** Add graceful event-loop integration, signal handling, crash reports, logs and clean shutdown tests.

**Gate P3:** End-to-end keyboard/mouse/window workflows verified on both WSIs; unsupported protocols degrade cleanly.

## Phase 4 — Full engine and asset parity (P1/P2)

- [ ] **LNX-044** Port sample scene, renderer/frame graph and all enabled Vulkan passes to native Linux.
- [ ] **LNX-045** Validate Black Mesh cluster generation, indirect draw, HZB, streaming and residency against Windows same-content fixtures.
- [ ] **LNX-046** Validate Black Horizon atmosphere, sun shadows, clipmaps, direct light, fog/cloud experimental paths and color output.
- [ ] **LNX-047** Implement portable GPU feature/capability gates and honest fallback for unsupported Vulkan features.
- [ ] **LNX-048** Test import pipeline for OBJ/GLB/BSX assets and path case sensitivity; reject missing assets with useful errors.
- [ ] **LNX-049** Port screenshot/readback, debugging controls and deterministic image-capture fixture runner.
- [ ] **LNX-050** Verify shader precision, viewport origin, render-target swizzle, gamma/HDR and CPU/GPU data ABI across drivers.
- [ ] **LNX-051** Establish cross-OS and cross-vendor visual tolerance metrics; preserve raw fixtures and explain deviations.
- [ ] **LNX-052** Add automated bounded reference scenes: empty, triangle, textured mesh, moving camera, resize, streaming and device loss.

**Gate P4:** Linux renders supported Black Engine scenes with independently validated visual evidence, asset streaming and honest capability gaps. No automatic claim of D3D12-equivalent features.

## Phase 5 — Quality, distribution, release (P1/P2)

- [ ] **LNX-053** Add headless/virtual-display CI smoke where possible; distinguish software ICD/Mesa from hardware results.
- [ ] **LNX-054** Establish physical hardware matrix: NVIDIA proprietary/Mesa, AMD RADV and Intel ANV (where devices are available).
- [ ] **LNX-055** Test supported Ubuntu LTS, Fedora, Arch and Linux Mint environments with minimum package requirements.
- [ ] **LNX-056** Run Vulkan validation layers, ASan/UBSan, crash recovery and long-run bounded soak tests with thermal limits.
- [ ] **LNX-057** Measure frame-time percentiles, CPU/GPU memory and loading time against equivalent Windows Vulkan workload and hardware; no idle-FPS claims.
- [ ] **LNX-058** Implement portable standalone archive and installed layout with licenses, shaders, checksums and version provenance.
- [ ] **LNX-059** Evaluate AppImage, Flatpak and distro-native packages after direct archive works; document sandbox/portal tradeoffs.
- [ ] **LNX-060** Publish automated release CI for Linux x86_64 with reproducible build metadata and unsigned-artifact notices.
- [ ] **LNX-061** Prepare Linux getting-started, common Vulkan/driver/Wayland/X11 troubleshooting and developer porting guides.
- [ ] **LNX-062** Recruit external Linux testers, validate issue reproductions and maintain a severity-ranked compatibility list.
- [ ] **LNX-063** Require separate Windows regression, Linux build, Linux runtime, hardware validation and feature qualification gates for release signoff.
- [ ] **LNX-064** Ship optional Linux preview only after verified clean-room installation, graphics hardware smoke, documented limitations and explicit release approval.

**Gate P5:** Downloadable Linux artifact works on supported real installations, carries a truthful compatibility table and does not regress the Windows release.

## Critical path and dependency order

`LNX-001 → 002/006/008 → 009–018 → 021–022 → 023/024–025 → 026–034 → 044/049 → 045–052 → 053–064`.

Input usability (035–043) should begin after 023/024 and be completed before public runtime signoff. CI runs in parallel, not as evidence of driver validation. Prefer **native Wayland + X11 parity**, avoid a Linux XWayland-only workaround marketed as full support.

## Definition of FULL Linux support

1. Compiles natively with supported GCC and Clang and no Windows SDK, Wine or resource compiler.
2. Launches a native Vulkan window on verified Wayland and X11; accurate presentation, input, resize, multiple monitors and clean teardown.
3. Runs supported real Black Engine scenes/assets with tested renderer functionality and documented non-parity.
4. Offers bounded hardware validation across supported vendors/distros and automated CI with actionable logs.
5. Ships an installable or portable x86_64 build with all runtime files and clear system requirements.
6. Maintains Windows correctness and documents explicit unimplemented features. Only after these gates pass may the release notes say **full Linux desktop support**.

## Immediate execution queue

1. Diagnose the existing Linux Actions failure and stabilize portable research CI (LNX-001/002).
2. Audit Win32 dependencies and create portable launch/OS architecture design (LNX-008/009).
3. Refactor CMake/runtime and get a Linux headless launch (LNX-010 through 020).
4. Build X11 + native Wayland windowing and Vulkan WSI sequentially, then parallel hardening (LNX-021 through 034).
5. Bring the smallest fully rendered scene first before claiming complete engine parity.

## Batch 9 asset runtime qualification (2026-12-22)

Native cooked .bchar static/animated assets, BSX v3 eight-influence storage, native Win32 character inspector, per-actor GPU residency lifecycle and licensed interchange corpus now have scoped acceptance evidence. The 11-asset offline Windows package passed 46/46 entry checks on RTX 4060 Vulkan/Direct3D 12 CPU/GPU paths; the identical cooked assets passed Linux CPU playback. Full format conformance, arbitrary source curves, full rig/mesh authoring, advanced animated render modes, clean-machine packaging and physical Linux graphics remain open. BAP-F001/F002/F003 are not marked fully complete. See [Batch 9 evidence](BLACK_ASSET_INTERCHANGE_BATCH_09.md).

## Batch 10: asset production qualification (2026-12-22)

Cooked .bchar v2 preserves supported native glTF curves exactly (v1 reader compatibility); FBX adds authored event/STEP boundary sampling and mixed rigid/skinned geometry. Core UV1 and shared OBJ/MTL material UV transforms expanded; native inspector now supports additive existing-bone TRS keys, numeric normalized vertex weights, clip transitions and persistent undo/redo. Static CRT, independent Fox GLB, dense 32-actor Scene PBR tests and source-independent offline archive verification were added. Windows and Linux CPU/headless suites are green; full specification coverage, rig/topology/paint-brush authoring, diverse clean retail GUI and physical Linux GPU remain unqualified. See [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md).

## Native interchange lessons and reusable qualification (2026-12-22)

For every new importer use shared portable targets and test Linux CPU decoding, exact cooked streams, archive extraction and reduced environment playback. Real physical Linux Vulkan rendering and GUI remain separate open release criteria.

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
