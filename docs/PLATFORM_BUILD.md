# Building Black Engine on different operating systems

## CI dependency integration (2026-12-30)

The five dependency PRs #2, #3, #4, #12 and #13 were integrated together against current main, retaining their pinned official Actions release commits. The old #2/#3 D3D12 benchmark failure was the diagnostics patch being reapplied to an already instrumented baseline; #4's historical BVG Windows job could not find Visual Studio 17 2022 on windows-2025. The current BVG workflow uses windows-2025-vs2026 and Visual Studio 18 2026.

The [baseline preparation helper](../tools/benchmark/prepare_native_ab_baseline.py) validates all four diagnostic markers, leaves a fully instrumented baseline byte-identical, applies the existing diagnostics-only patch to a genuine legacy baseline, and refuses partial or duplicate instrumentation. Local qualification: 11/11 paired-evidence and preparation tests, exact no-op on the current renderer, successful patch on pre-diagnostics revision 864c20e, all 43 action pin occurrences verified against their five official release tags, and YAML parsing. Hosted checks and real Pages deployment are separate gates; neither a local test nor software WARP is physical GPU proof.

Dependabot version updates are grouped into one weekly GitHub Actions PR with an open PR limit of one, retaining update checks rather than disabling them. Engine runtime and benchmark performance conclusions are unchanged.

## Historical source qualification (2026-12-25)

Native source [f8fb86a](https://github.com/kiacoder/black-engine/commit/f8fb86afa3c197a488843c3e8e46faa9ade8b6d8) passed all five applicable hosted workflows (10/10 jobs), with the preceding 73c9780 browser build workflow 7/7. Actual F2 editor, D3D12/Vulkan framebuffer, normal/high-contrast Windows UIA and NVDA results are documented in the [audit retrospective](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md). For current source build use the existing native build tree; package instructions below refer to their earlier declared release identities. Skipped hardware steps remain unqualified.

## Native interchange lessons and reusable qualification (2026-12-22)

Use the same bounded CPU adapter and test fixtures on MSVC, GCC and Clang. Batch 10 Windows MSVC /MT PE audit confirms direct VC/UCRT runtime imports absent, still needs OS graphics components/Vulkan loader. Linux WSL CPU and separate software surface probes are not physical graphics qualification. Fresh extracted/headless independent CI and the real native GPU matrix are separate proof types.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)

**Asset compatibility:** [Black Asset Pipeline](BLACK_ASSET_PIPELINE_ROADMAP.md) requires equivalent semantic/CPU fixtures in Windows and Linux CI; optional SDK bridges and physical GPU capabilities are qualified separately.

## Linux native graphics support boundary

**Unsupported in this development preview:** the production Linux GPU renderer and graphical Linux release. Linux supports the portable CPU/headless tools and separately built Vulkan X11/Wayland research probes using a software ICD in CI. A Vulkan API enumerated device may be software; that is not physical GPU qualification. The existing native graphics application remains Windows-only. No feature or CPU path is removed.

Use BLACK_ENGINE_REQUIRE_NATIVE_GRAPHICS=ON when a build explicitly requires the native graphics application. CMake rejects that request on non-Windows platforms or with BLACK_ENGINE_CPU_ONLY=ON, rather than silently producing a CPU research build. Default and explicit CPU configurations continue to work.

The actual hardware gate stays open: qualify native production Linux X11 and Wayland presentation, resize/recovery, rendering/readback and assets with physical NVIDIA, AMD and Intel adapters and recorded driver versions on authorized hardware. No self-hosted runner or public Linux graphics release is enabled. See [Linux capability evidence](BLACK_ENGINE_LINUX_CAPABILITY_STATUS.md).

## Experimental browser preview

The browser target is a first-party RHI sample scene, not the native desktop renderer or Project Horizon. WebGL 1/2 and WebGPU build independently; the same controls and sample pixels are checked without substituting a backend. Black-Mesh streaming, Horizon/PBR scene parity, importer/editor integration and CPU/GPU parity are separate, unqualified release gates. The generated page explicitly identifies the preview scope.

Build with an installed Emscripten SDK, then test with installed Chrome/Chromium and Node 22 or newer:

    python tools/browser/build_wasm.py webgl2 --emsdk <existing-sdk> --out <existing-output>
    python tools/browser/run_browser_smoke.py webgl2 --out <existing-output>

Select webgl1 or webgpu for the other targets. The smoke runner serves only the generated artifacts on an ephemeral loopback port and verifies ordinary and ultrawide sample pixels plus camera movement. All three browser targets additionally check zero-size canvas suspension, same-context/device shrink/grow with fresh sample and clear pixels, and real render extent after interactive camera movement (the fixed-camera diagnostic is skipped). WebGPU also checks draw paging, repeated readback, input precisely during a pending asynchronous copy and a fresh second readback, and compiler diagnostics. The expected backend is asserted. The CI matrix tests both SDK versions and the same strict smoke command. Before WebGPU smoke on hosted CI, a separate secure-loopback browser probe checks API and adapter availability (exit 77 for unavailable only). If unavailable, CI explicitly marks WebGPU runtime NOT RUN and skips the smoke step; compile/link and deterministic shim tests still run. Adapter probe errors and real renderer failures fail CI. Local smoke remains strict. A skipped runtime is not evidence of renderer support. Both SDKs are compiled in hosted CI; browser runtime qualification can be performed on the exact CI-built artifacts on an authorized local GPU. Main-push WebGPU jobs publish only the four preview files and a manifest containing their hashes, SDK and commit. To replay both exact artifacts use authenticated GitHub CLI and: `python tools/browser/verify_ci_webgpu_artifact.py --run-id <browser-workflow-run-id> --commit <full-main-commit-sha>`. The tool verifies run identity, manifest and hashes, then executes all strict WebGPU smoke scenarios with the installed browser, without unsafe flags or runner registration. This proves experimental preview behavior on the local adapter, not hosted GPU availability or full native renderer parity. A separate Windows-hosted WebGPU lane attempts the same normal-browser capability and real preview checks on pinned 7.0.0, with explicit NOT RUN for an unavailable adapter. The single-threaded WASM page reader uses cooperative owner polling (one charged page per streaming pump) rather than native C++20 worker threads. It can decode validated byte ranges already present in its filesystem; native BSX mapping/writing and full production scene streaming remain unqualified. The browser CI also runs a real WASM cooperative page-reader regression in Node on both SDK profiles. Both SDK profiles also execute the actual RGBE exposure/decoder regression in WASM; older SDK compile failures collect all translation-unit syntax errors before failing.

### Verified browser qualification (2026-12-25)

[Browser workflow run 51797577059](https://github.com/kiacoder/black-engine/actions/runs/51797577059) at main commit e1d3afd (2026-12-25) passed all seven jobs. Both SDK profiles (4.0.9 and 7.0.0) compiled, linked and validated WASM for WebGL 1, WebGL 2 and WebGPU; four hosted real WebGL smoke lanes passed. Both SDKs passed the cooperative page-reader and RGBE WASM regressions. Hosted WebGPU graphics were explicitly NOT RUN on both Linux SDK lanes and the pinned Windows lane because the normal browser probe found no adapter.

The local artifact verification command was executed on THINKCOCO with the run ID above and full commit e1d3afdffc1025fbf0e6158078aacc08f8670aaa. It validated main-push identity, SDK and SHA-256 manifest for the exact four preview files, then ran installed Chrome WebGPU on artifacts 17853381274 (4.0.9) and 17853226533 (7.0.0). Both passed all four scenarios (8/8 total): ordinary pixels including collapse/resize and movement without drift; ultrawide pixels; 34 draws across three reusable uniform pages with live resize and shader diagnostics; pending asynchronous copy/input with fresh subsequent readback. Zero device errors. No hosted GPU availability, native renderer parity, or production scene support is inferred.

## Project Horizon mountain-base preview on Windows (2026-12-20)

Configure the Win64 Release build with the Vulkan headers option described below and build target **black_engine**. Run [run-project-horizon-cumulus.cmd](../run-project-horizon-cumulus.cmd) from the checkout; it selects Project Horizon and defaults to Vulkan. The optional d3d12 argument selects the native Direct3D 12 path. The launcher searches only checkout-local build paths and supports user-supplied **BLACK_ENGINE_HORIZON_EXE** and **BLACK_ENGINE_HORIZON_ROOT** for an explicit external executable or complete asset root. It waits for the child and propagates its exit code; play/remaster preserve the caller's optional **BLACK_ENGINE_GPU** adapter hint instead of forcing NVIDIA. The mountain-base artifact bundle containing scene geometry and materials is separately required; the PNG is only the sky atlas. Native Windows Vulkan was verified on the documented scene/build. The December 20 D3D12 startup timeout was subsequently corrected and tested in the [December 23 startup qualification](BLACK_ENGINE_BE002_STARTUP_QUALIFICATION.md). These are dated hardware qualification results. The [December 25 complete Windows x64 preview ZIP](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/black-engine-project-horizon-mountain-base-windows-x64.zip) includes the executable, world and sky without a separate asset download. Verify its [SHA-256 manifest](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/SHA256SUMS-Project-Horizon-20261225.txt), extract everything, and open Black-Engine-Project-Horizon.exe or Play Project Horizon.cmd. The exact package passed CPU-only asset validation; the packaged executable was not freshly GPU-tested. [Verification scope](PUBLIC_PREVIEW.md#availability-and-verification). Linux CPU tests do not imply a native interactive build there. [Actual mountain-base captures](PROJECT_HORIZON_GALLERY.md).


[Project Horizon cumulus guide](PROJECT_HORIZON_CUMULUS_SKY.md)

**Full Linux target is now formally planned, not shipped.** The [64-task native Linux roadmap](BLACK_ENGINE_LINUX_ROADMAP.md) covers Wayland and X11, Vulkan WSI, asset portability, input, CI, hardware verification and packaging. Current Linux commands below still build **only the CPU research subset**. Do not describe the Windows executable or this CPU subset as Linux renderer support.

For precise target-by-target compile/start/pixel/qualification/shipping status, see the [Linux capability evidence matrix](BLACK_ENGINE_LINUX_CAPABILITY_STATUS.md).

The native graphics application is currently Windows x64 only. Vulkan is an API,
not an operating system abstraction: the current backend creates a Win32 surface,
and the executable, diagnostics and several RHI backends use Windows APIs.
Removing the Windows Resource Compiler alone does not port the renderer.

## Linux / macOS: CPU research subset

Use CMake 3.25+ and a C++23-capable compiler. A non-Windows configuration selects
the CPU-only research subset automatically:

    cmake -S . -B build-cpu -DCMAKE_BUILD_TYPE=Release
    cmake --build build-cpu --parallel 2
    ctest --test-dir build-cpu --output-on-failure

This builds CPU geometry validation, mesh clustering, projected-error LOD,
directional shadow page planning and frame graph tests. It does not produce the
graphics application or a native Vulkan executable. On Windows the same subset
can be selected with -DBLACK_ENGINE_CPU_ONLY=ON. Non-Windows runtime support
remains unqualified; reports and patches are welcome.

## Vulkan SDK discovery

The native build now uses standard CMake Vulkan discovery and system include
paths. No developer-specific SDK directory is embedded in the build. An
explicit -DBLACK_ENGINE_VULKAN_HEADERS=/path/to/include override is supported
for header-only SDKs. The RHI loads Vulkan dynamically, so headers alone are
sufficient to configure the native Windows build.

On Linux, install the Vulkan development package (e.g. libvulkan-dev on
Debian/Ubuntu, vulkan-devel on Fedora, vulkan-headers and vulkan-icd-loader
on Arch). To validate header discovery without the Windows renderer:

    cmake -S . -B build-cpu -DBLACK_ENGINE_CHECK_VULKAN_HEADERS=ON

This is a discovery check, not a Linux graphics executable.

## Linux X11 and Wayland Vulkan one-frame probes (standalone)

The Linux research CMake project can optionally build two **real native WSI smoke executables**, separate from the production engine. Both successfully compiled and presented a single clear frame using Mesa software Vulkan on Ubuntu 24.04 in [Actions run 49773348849](https://github.com/kiacoder/black-engine/actions/runs/49773348849), commit `51e2de6` (GCC + Clang, 9/9 CPU tests per compiler). The X11 probe creates an Xlib window and Vulkan Xlib surface; the Wayland probe connects to a compositor, obtains an xdg-shell toplevel configure, and creates a Wayland Vulkan surface. Each creates a swapchain, clears one image and presents it. A subsequent [CI run 49775099338](https://github.com/kiacoder/black-engine/actions/runs/49775099338) also passed **GCC and Clang X11/Wayland coherent 1x1 swapchain pixel readback**, verifying RGBA=(20,61,115,255) for all four combinations with requested Khronos validation layers. Full renderer, resize loop, production shaders, real hardware, screenshot-wide visual parity and release readiness are **not** established.

Ubuntu 24.04 development dependencies:

```sh
sudo apt-get install libvulkan-dev mesa-vulkan-drivers libx11-dev libwayland-dev \
  libwayland-bin wayland-protocols xvfb xauth weston
cmake -S . -B build-wsi -DCMAKE_BUILD_TYPE=Release \
  -DBLACK_ENGINE_CHECK_VULKAN_HEADERS=ON \
  -DBLACK_ENGINE_X11_PROBE=ON -DBLACK_ENGINE_WAYLAND_PROBE=ON
cmake --build build-wsi --parallel 2
ctest --test-dir build-wsi --output-on-failure --timeout 90
timeout 30s xvfb-run -a ./build-wsi/black_linux_x11_probe
```

For Wayland, start an existing native session or a **temporary headless Weston session**; the exact bounded test setup and cleanup are documented in `.github/workflows/linux-research.yml`. On headless CI software drivers are permitted. These tests are not a benchmark and should not be used to stress GPU hardware.



## Windows native application

Use Visual Studio with Desktop development with C++, a Windows SDK, CMake 3.25+
and Vulkan headers. See README and the Windows workflow for the exact commands.
The Windows executable cannot run natively on Linux or macOS.

The [local opt-in crash diagnostics](CRASH_DIAGNOSTICS.md) are disabled by default, do not upload, and must use an existing private local evidence directory. A dump is sensitive; diagnostics do not establish the cause of the historical D3D12 teardown failure.

## Porting work

Separate window/input/timing and OS-specific diagnostics/file mapping, implement
Vulkan surface and loader support for the target OS, gate Direct3D and Win32
OpenGL backends, remove MSVC-only flags from non-MSVC targets, then validate
shader loading, swapchain, presentation and rendering on actual hardware.

## Windows and Linux change policy
Shared engine features should target Windows and Linux together on main. Keep OS-specific APIs behind platform/backend adapters with a shared contract test; preserve Windows-specific functionality and expose unsupported capabilities explicitly rather than silently dropping features. A Windows-only path is not a Linux pass.

Use native Windows build/smoke and Linux GCC/Clang checks for shared code. For windowing and presentation changes, require both X11 and Wayland software Vulkan probes as a minimum, then qualify the actual feature with a representative Linux runtime workload and physical hardware before claiming parity. Record unsupported paths and assign the missing verification. See the [Linux capability status](BLACK_ENGINE_LINUX_CAPABILITY_STATUS.md) and [full roadmap](BLACK_ENGINE_LINUX_ROADMAP.md).

## Scene interchange Batches 28–29 (2026-12-23)

Real native cache and character latency profiling adds bounded 100–2000 iteration modes, 30 warmup frames, measured CPU stage/pose/render/deform wall times and serial-matched renderer GPU Frame-scope p50/p99/max. Fixed missed GPU samples by draining every completed timestamp, requiring exact sample coverage; separates retained static playback from explicitly forced restaging. 31/31 Windows and 11/11 WSL functional qualification, 20 total 180-frame Windows native Vulkan/D3D12 timing runs with complete 3,600 GPU observations, plus 4 post-hardening native 100-frame checks and 42/42 matching prior capture images. Warehouse Blender resident GPU skin CPU-wall p50 0.779 ms Vulkan / 0.572 ms D3D12 versus CPU skin 10.592 / 10.556 ms. G-05 gains bounded real timing evidence, not displayed FPS, peak process memory or broad target budgets. Batch 26–27 exact hosted CI all green; BAP-F004/F005/F006 remain open for broader semantics, real isolation, independent clean machine and physical Linux graphics. [Batch 28](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_28.md) | [Batch 29](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_29.md).

### Windows application diagnostics and startup (2026-12-25)

The native desktop entry point accepts `--no-dialog` to suppress startup dialogs, `--verify-horizon-assets` for CPU-only asset closure, and the opt-in `--verify-render-retry` for a bounded hidden foundation scene exercising the existing completed-fence simulated-loss seam. The last option is diagnostic only and never removes the device. It checks the real application message-loop retry and exact recovered image; it is not a heavy GPU stress test. Unknown command-line arguments and invalid `BLACK_ENGINE_BACKEND` values fail before native window/device startup. Accepted backends: d3d12, d3d11, d3d9, direct3d, vulkan, opengl (case insensitive). An empty backend uses the normal foundation or packaged Horizon default.

Per-run startup, scene-loader and runtime failure logs are written under `%LOCALAPPDATA%/Black Engine/Logs/project_horizon_boot-<pid>.log`, never to the executable working directory. Startup errors can show the log path; renderer failures are returned as data and do not open modal dialogs. The main loop retries two times after the first unsuccessful render (250ms then 500ms), reports the exact failure, and stops after the third failure until explicit resize/recovery. The first valid PDH rate sample is labeled unavailable until sampled rather than guessed. The stable process-specific engine/memory counter sets reuse the PDH query. GPU utilization remains a sum of the process's engines, not whole-adapter utilization.

### Portable preview profiles, input and configuration (2026-12-25)

Use the unified profile entry point without creating another checkout or changing the existing preview layout:

    python tools/launch_preview.py --list
    python tools/launch_preview.py --profile project-horizon-cumulus --dry-run
    python tools/launch_preview.py --profile project-horizon-cumulus --exe <existing black_engine.exe> --verify
    python tools/launch_preview.py --profile horizon --backend vulkan --aerial
    sh run-black-engine.sh --profile webgl2 --dry-run

Windows also has run-black-engine.cmd. The central registry covers all retained legacy root run-black-horizon and run-project-horizon CMD presets; those files remain for compatibility, but prefer the unified launcher for new work. Native launch is explicitly Windows-only. On Ubuntu/macOS choose a browser smoke profile (webgl1, webgl2 or webgpu) with the existing WASM build directory, not an unsupported native executable. Dry-run prints only the explicit profile delta and never executes the app. No silent backend substitution and no dependency download.

The [environment reference](ENVIRONMENT_VARIABLES.md) is generated from literal native and launcher names, with 123 options at this checkpoint and an automated drift check. Public app binary flags accept 0/1; invalid values, unknown demo/backend names, malformed keyboard mappings and nonfinite/out-of-range capture/exposure settings are rejected. Engine env.h provides typed flag and finite float parsers; specialized experimental renderer variables keep their existing contracts, and the inventory does not imply they are production-qualified.

Keyboard controls: WASD, Space (rise/jump), Ctrl (descend), Shift (sprint); arrow keys now look without a mouse. Set BLACK_ENGINE_KEYS before startup to remap, for example forward=UP;look_up=W. Action names are forward, back, left, right, rise, descend, sprint, look_left, look_right, look_up, look_down. Key names are non-reserved A-Z, SPACE, CTRL, SHIFT, LEFT, RIGHT, UP, DOWN. Bindings must be unique; swap both conflicting action names in one setting. Existing gameplay shortcut keys remain reserved. The app preserves the IME and releases held movement on focus loss or composition; no global async keyboard polling. Optional system XInput maps left stick to movement, right stick to look, A/B rise/descend and left shoulder sprint. Physical controller qualification is outstanding; mapping/disconnect and message/IME/focus behavior passed CPU/native hidden-window tests. V toggles reduced idle/weather animation; BLACK_ENGINE_REDUCED_MOTION=1 selects that initial mode.

Offline image-authoring tools use the portable font helper, preserving Segoe UI on Windows, otherwise DejaVu Sans/Arial or Pillow's bundled default. BLACK_ENGINE_FONT overrides the regular face; BLACK_ENGINE_FONT_BOLD optionally overrides bold (otherwise regular override applies). Invalid explicit font paths fail clearly. This is portable font selection in the named offline tools, not a Linux native renderer claim.

## Native scene editor and accessibility probes (2026-12-25)

**Current source update, 29 December 2026:** [Native level editor and portable projects](BLACK_ENGINE_EDITOR.md) is the current guide; the December 25 flat-dialog accessibility report below is historical. The source editor now opens the compact workspace with actual object hierarchy, volumetric gizmos and portable projects. Build the Windows Release target black_engine, then use run-project-horizon-cumulus.cmd d3d12 --editor (authorized local demo assets required) or F2 in the native application. Use Ctrl+S or File > Save As for .beproject, Tools > Manage Project Scenes for multiple levels, and File > Save Semantic Project As (V8) to opt into semantic storage. Save, recovery and file opening use background CPU staging. A normal public clone does not include all local Horizon assets; the existing public playable package is a separate, older release.

Current local verification includes --verify-editor --no-dialog and --verify-editor-render --no-dialog with Direct3D 12 WARP, plus the eight application/editor/weather CTests and --verify-horizon-assets where authorized assets are present. The merged source passed 11/11 scoped CTests and all three native executable probes (editor, WARP render and Horizon asset preflight, exit 0); the 89 named Windows CI target gate is configured but hosted qualification remains revision-specific. WARP is a CPU software device, not physical GPU qualification. Test coverage for the expanded accessibility workspace is not equivalent to the original live NVDA/high-contrast pass.

Press F2 in the Windows app or launch black_engine.exe --editor to open the modeless scene editor. It lists the existing flat Scene entities, edits translation while preserving rotation/scale, edits color/metallic/roughness with validated independent material ownership, duplicates an entity, edits atmosphere, and exposes baked-sky parameters with bounded undo/redo. Apply changes to the live scene; invalid values and stale entity snapshots are refused. This is a minimal in-memory editor, not a nested hierarchy, asset-authoring or project-persistence system. Material cloning is bounded; existing meshes are shared until material edits need a copy. Baked-sky enable requires a valid atlas.

Use --verify-editor for a bounded CPU-only native control probe; --editor-audit opens a CPU-only audit dialog for up to 30 seconds; --verify-editor-render performs one bounded native framebuffer comparison in the foundation scene. The latter was verified on D3D12 and Vulkan. The editor uses regular Windows controls and system colors, with named MSAA/UI Automation metadata, Value/Invoke/Toggle patterns and keyboard traversal.

Run the repeatable independent Windows UI Automation regression against an existing Release build:

    powershell -NoProfile -File tools/verify_scene_editor_accessibility.ps1 -Executable <existing black_engine.exe>

It verifies all 26 focusable names, selected entity list value, edit/invoke/toggle patterns, accessible success/error status, preservation after rejected edits, keyboard traversal and MSAA metadata. Add -RequireHighContrast when Windows high contrast is already active. The script does not change Windows settings or install any screen reader. Actual Windows high-contrast verification and official NVDA 2026.3.3 speech qualification passed on 2026-12-25; no native macOS editor exists, so VoiceOver is outside this supported native scope.

Related evidence · [Native import test history](BLACK_ASSET_PIPELINE_ROADMAP.md#native-importer-evidence) · [Native importer milestone](BLACK_ASSET_PIPELINE_ROADMAP.md#essential-native-import-milestone-complete-2026-12-22) · [Scene interchange reports by batch](../wiki/Scene-Interchange-Production-Gates.md#evidence-by-batch)
