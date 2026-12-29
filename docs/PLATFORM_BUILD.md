# Building Black Engine on different operating systems

## Current source qualification (2026-12-25)

Native source [f8fb86a](https://github.com/kiacoder/black-engine/commit/f8fb86afa3c197a488843c3e8e46faa9ade8b6d8) passed all five applicable hosted workflows (10/10 jobs), with the preceding 73c9780 browser build workflow 7/7. Actual F2 editor, D3D12/Vulkan framebuffer, normal/high-contrast Windows UIA and NVDA results are documented in the [audit retrospective](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md). For current source build use the existing native build tree; package instructions below refer to their earlier declared release identities. Skipped hardware steps remain unqualified.

## Native interchange lessons and reusable qualification (2026-12-22)

Use the same bounded CPU adapter and test fixtures on MSVC, GCC and Clang. Batch 10 Windows MSVC /MT PE audit confirms direct VC/UCRT runtime imports absent, still needs OS graphics components/Vulkan loader. Linux WSL CPU and separate software surface probes are not physical graphics qualification. Fresh extracted/headless independent CI and the real native GPU matrix are separate proof types.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)

**Essential interchange Batch 8:** [Native Scene PBR animation and format fidelity](BLACK_ASSET_INTERCHANGE_BATCH_08.md) closes ordinary GPU-resident PBR/shadow rendering, 8-influence GLB/glTF/FBX skinning, FBX texture and blendshape support, quantization subset and OBJ/MTL normal maps. [Batch 9 production acceptance plan](BLACK_ASSET_INTERCHANGE_BATCH_09_PLAN.md) covers versioned cook/editor/runtime, broad asset coverage and platform qualification; remaining unsupported render modes are explicit.

**Essential interchange Batch 7:** [GPU-resident animation, state transitions, root motion and morphs](BLACK_ASSET_INTERCHANGE_BATCH_07.md). Native D3D12/Vulkan flat preview consumes GPU-deformed vertices directly; CPU fallback, 32-character checks and larger rigs are verified. Dedicated flat preview history; ordinary native PBR superseded by Batch 8 above.

**Essential interchange Batch 6:** [FBX rig, GPU compute skinning and native playback](BLACK_ASSET_INTERCHANGE_BATCH_06.md). D3D12/Vulkan native readbacks and CPU oracle parity verified; historical synchronous diagnostic path retained; superseded by resident preview above.

**Essential interchange Batch 5:** [GLB/glTF native skeletal CPU skinning](BLACK_ASSET_INTERCHANGE_BATCH_05.md) verifies four-influence vertex deformation, joint matrices and native Scene pose replacement against original Blender data. FBX skinning, morphs, runtime/GPU playback and full acceptance remain open.

**Essential interchange Batch 3:** [Sparse accessors, normals/colors, material maps, FBX motion and JPEG](BLACK_ASSET_INTERCHANGE_BATCH_03.md). Full rigged animation, editable scene hierarchy, visual/cook qualification and remaining semantic features are still required.

**Essential interchange Batch 4:** [GLB/glTF native transform animation](BLACK_ASSET_INTERCHANGE_BATCH_04.md) supports LINEAR, STEP and CUBICSPLINE on immutable CPU node poses. Skinning, morphs, editable scene linkage and visual/cook qualification remain open.

**Essential interchange Batch 2:** [Multi-part static import, material libraries, evidence and full-coverage gates](BLACK_ASSET_INTERCHANGE_BATCH_02.md). Do not declare complete format support until all qualified feature gates are met.

**Essential interchange Batch 1:** [Supported CPU subset, CLI, validation and remaining gates](BLACK_ASSET_INTERCHANGE_BATCH_01.md). GLB/glTF, FBX and OBJ/MTL static ingestion verified; scene editing, cooked launch and visual/GPU parity are not claimed.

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

Configure the Win64 Release build with the Vulkan headers option described below and build target **black_engine**. Run [run-project-horizon-cumulus.cmd](../run-project-horizon-cumulus.cmd) from the checkout; it selects Project Horizon and defaults to Vulkan. The optional d3d12 argument selects the native Direct3D 12 path. The launcher checks supported local build locations and supports a user-supplied **BLACK_ENGINE_HORIZON_EXE** and **BLACK_ENGINE_HORIZON_ROOT** for the complete asset root. The mountain-base artifact bundle containing scene geometry and materials is separately required; the PNG is only the sky atlas. Native Windows Vulkan was verified on the documented scene/build. The December 20 D3D12 startup timeout was subsequently corrected and tested in the [December 23 startup qualification](BLACK_ENGINE_BE002_STARTUP_QUALIFICATION.md). These are dated hardware qualification results. The [December 25 complete Windows x64 preview ZIP](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/black-engine-project-horizon-mountain-base-windows-x64.zip) includes the executable, world and sky without a separate asset download. Verify its [SHA-256 manifest](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/SHA256SUMS-Project-Horizon-20261225.txt), extract everything, and open Black-Engine-Project-Horizon.exe or Play Project Horizon.cmd. The exact package passed CPU-only asset validation; the packaged executable was not freshly GPU-tested. [Verification scope](PUBLIC_PREVIEW.md#availability-and-verification). Linux CPU tests do not imply a native interactive build there. [Actual mountain-base captures](PROJECT_HORIZON_GALLERY.md).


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

## Batch 9 asset runtime qualification (2026-12-22)

Native cooked .bchar static/animated assets, BSX v3 eight-influence storage, native Win32 character inspector, per-actor GPU residency lifecycle and licensed interchange corpus now have scoped acceptance evidence. The 11-asset offline Windows package passed 46/46 entry checks on RTX 4060 Vulkan/Direct3D 12 CPU/GPU paths; the identical cooked assets passed Linux CPU playback. Full format conformance, arbitrary source curves, full rig/mesh authoring, advanced animated render modes, clean-machine packaging and physical Linux graphics remain open. BAP-F001/F002/F003 are not marked fully complete. See [Batch 9 evidence](BLACK_ASSET_INTERCHANGE_BATCH_09.md).

## Batch 10: asset production qualification (2026-12-22)

Cooked .bchar v2 preserves supported native glTF curves exactly (v1 reader compatibility); FBX adds authored event/STEP boundary sampling and mixed rigid/skinned geometry. Core UV1 and shared OBJ/MTL material UV transforms expanded; native inspector now supports additive existing-bone TRS keys, numeric normalized vertex weights, clip transitions and persistent undo/redo. Static CRT, independent Fox GLB, dense 32-actor Scene PBR tests and source-independent offline archive verification were added. Windows and Linux CPU/headless suites are green; full specification coverage, rig/topology/paint-brush authoring, diverse clean retail GUI and physical Linux GPU remain unqualified. See [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md).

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
