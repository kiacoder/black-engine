# Black Engine — Universal RHI Audit (initial code inventory)

## New evidence from the separate review worktree (2026-12-20)

Project Horizon baked sky succeeded on native Windows Vulkan in the local review worktree. Direct3D 12 did not finish starting in its verification window; no cross-API parity mark. The standalone game CPU renderer is separate. This does not close UNI-ARC-001.

[Project Horizon cumulus guide](PROJECT_HORIZON_CUMULUS_SKY.md)

2026-12-16. UNI-ARC-001 **in progress**, not completed. Inspected THINKCOCO local worktree `<historical-worktree-root>`, branch `feature/linux-platform-roadmap-20261216`, commit `df21cdb`. All work limited to THINKCOCO; no VPS/server deployment.

## Verified source inventory

| Target | Evidence in source | Current validation status |
|---|---|---|
| Direct3D 9 | `engine/rhi/rhi_d3d9.cpp` (30,134 bytes), factory dispatch for Direct3D generation 9; CMake tests `rhi_d3d9` | Native Windows implementation exists; no fresh hardware runtime test in this audit |
| Direct3D 11 | `rhi_d3d11.cpp` (37,579 bytes), generation 11 factory; `rhi_d3d11` / `rhi_d3d11_igpu` tests declared | Native Windows implementation exists; runtime validation outstanding |
| Direct3D 12 | `rhi_d3d12.cpp` (203,964 bytes), default Direct3D factory; D3D12 startup/runtime test targets declared | Native Windows implementation exists; runtime validation outstanding |
| Vulkan | `rhi_vulkan.cpp` (411,856 bytes), factory dispatch; Vulkan test targets declared | Windows RHI exists; Linux X11/Wayland Vulkan **standalone surface probes** verified in prior CI, not a Linux engine renderer |
| OpenGL | `rhi_opengl.cpp` (42,625 bytes), factory dispatch; OpenGL test targets declared | Native Windows implementation exists; Linux engine backend unverified |
| WebGL 2 | `rhi_webgl.cpp` (22,087 bytes), WASM-only factory define | Browser-specific target; browser/runtime conformance not checked here |
| WebGL 1 | `rhi_webgl1.cpp` (21,526 bytes), WASM-only factory define | Browser-specific target; browser/runtime conformance not checked here |
| WebGPU | `rhi_webgpu.cpp` (24,375 bytes), WASM-only factory define | Browser-specific target; browser/runtime conformance not checked here |

The factory `engine/rhi/rhi_device.cpp` selects `Api::Direct3D` by `direct3DGeneration.major` (9, 11, otherwise D3D12); Vulkan and OpenGL are explicit. Web backends are mutually compiled into WASM-only configurations. Direct3D versions are separate implementations of one API family; CMake native `black_rhi` currently compiles five native backends. Code presence or CTest declarations **do not** mean feature parity, passing GPU tests or public release support.

## Cross-platform blocker

Root CMake returns into `cmake/PortableResearch.cmake` whenever `NOT WIN32` or `BLACK_ENGINE_CPU_ONLY`. Thus Linux currently builds CPU research and standalone probes, not the native `black_rhi` target or full application. Existing Linux work already has a portable platform contract, loader and X11/Wayland surface probes, but not integrated presentation/swapchain/graphics runtime.

## THINKCOCO environment

- Windows worktree on branch `feature/linux-platform-roadmap-20261216`, clean at `df21cdb` on inspection.
- WSL2 Ubuntu is installed and running, reporting **Ubuntu 26.04.1 LTS**, x86_64, `/usr/bin/g++` present. In bounded probe, `cmake`, `clang++` and `/usr/include/vulkan/vulkan.h` were not found on PATH/default path. WSL warning notes localhost proxy configuration not mirrored; no network install attempted.
- Other WSL distributions include Kali and docker-desktop. User explicitly chose THINKCOCO only, so no remote server worker.

## Next bounded actions

1. Inspect `rhi_types.h` / `rhi_device.h` and `rhi_capabilities.*` for resource format, 2D and 3D feature-tier coverage, API/version conflation and Win32 handle leakage.
2. Build a capability-and-test matrix based on runtime evidence rather than filenames.
3. Re-check native Windows build incrementally with CPU/memory constraints and without graphics stress tests.
4. Align Linux dependencies **locally on THINKCOCO**, preferably without modifying its existing Ubuntu environment until explicitly scoped; finish Linux native Vulkan window-system-neutral surface and presentation architecture.
5. Define unified 2D and 3D RHI conformance scenes. Mark UNI-ARC-001 complete only after platform/backend audit and evidence links.

No project code, deployment, backend support status or release was changed by this audit.

## Factory dispatch correction

Found that Direct3D generation 10 and other unimplemented generations silently selected D3D12. Corrected factory to accept major 9, 11, 12 only and return explicit error otherwise. Native build/test verification pending. Registry tier entries are theoretical API targets, not runtime guarantees; actual IDevice capability methods must govern renderer paths. DeviceDesc still has untyped nativeWindow and a Windows-oriented debug name; typed surface migration remains open.

## Portable RHI foundation batch — verified on THINKCOCO

Commit 15ffa42 and preceding changes: shared D3D generation selector, appended typed NativeWindow to DeviceDesc preserving legacy aggregate field order, factory validation of conflicting/malformed descriptors, explicit rejection of unsupported typed protocols, feature-mask requirement helper, and portable capability library/test. Added missing FeaturesForTier definition forwarding to existing tier mapping. Local Ubuntu WSL GCC C++23 with -Wall -Wextra -Wpedantic -Werror passed 20 CHECK cases; local MSVC Release CTest rhi_selection passed 1/1. No GPU work. These tests exercise pure selection/registry logic, not the full factory or renderer. Full Windows backend compilation and Linux WSI integration remain pending. UNI-ARC-001/003/004 and LNX-014 remain partial. Server deployment deferred; THINKCOCO only.

## Wayland desktop lifecycle source batch

Implemented xdg_wm_base discovery and ping/pong, xdg_surface and xdg_toplevel roles, initial configure acknowledgement, size/close callbacks, ordered destruction, and generated protocol bindings in optional CMake target (commits 2e59f09 and 0461f83). Requires wayland-protocols and wayland-scanner. No buffer attached, no mapped desktop window or swapchain presentation claimed. Local builds deferred while Agent B holds CPU slot; source changes unverified. LNX-024/025 partial.

## Linux presentation prerequisites batch

Shared Vulkan probe now enumerates physical devices, checks graphics/present queue support on the actual surface, checks nonempty surface format and present mode lists, checks color attachment usage and VK_KHR_swapchain extension availability. Both X11 and Wayland probes use the helper. Combined graphics/present queue required for this probe; separate queues, actual format selection, logical device, swapchain creation and presentation remain open. Source-only, not yet compiled. Local Ubuntu dependency inspection command was rejected by device command policy; no workaround attempted. Agent B released build slot, but no GPU tests started.

## Swapchain creation source batch

Selected actual physical device and combined graphics/present queue, enumerated formats and FIFO modes, negotiated extent and image count, selected supported composite alpha, created logical device with swapchain extension, retrieved queue, created swapchain and checked image count, destroyed resources. Integrated both Linux probes. Commits f12a583 through 551d56c. No image acquisition, command recording, submission or present yet. No local build while Agent B holds CPU slot; unverified source. LNX-027/028/029/030 partial.

## Single-frame presentation source checkpoint

Added swapchain image enumeration, binary semaphore synchronization, command pool/buffer allocation, bounded image acquisition, transfer layout transition, blue clear, present layout transition, queue submission/presentation and idle/cleanup. Requires transfer-destination swapchain usage. Commits 93eaa8a through 533eb13. Source only; no local GPU test or compile, no claim of displayed pixels. Device idle can block on driver failure; run probe with external timeout. Full renderer, resize/recreation and separate present queues remain open.

## Separate graphics/present queues

Source now prefers a combined family but falls back to distinct graphics and present families; creates one or two device queues, retrieves both, uses concurrent swapchain sharing for distinct families, submits on graphics and presents on presentation queue with semaphore dependency. Commits 8fab036 through 3de8f3d. Native compile/runtime unverified; local graphics headers absent. No local builds during B/C coordination.

## Discovery resource safety

First-frame probe bounds swapchain image count at 64; presentation probe bounds physical devices at 64, queue families at 64, formats and modes at 256 each and extensions at 1024, verifying second enumeration counts before using result buffers. Commits 916e575, 0f6d4cb and follow-up. Source-only; not native compiled or validated against a compositor. CI run discovery returned no run for prior 1242380 push (not evidence of success). Hardware, distro and compositor support remain unverified.

## Source-only Vulkan probe follow-up — 2026-12-16

At `51e2de6` the first-frame helper acquires with both semaphore and fence, waits on the fence within two seconds, submits a transfer clear on the graphics queue, and presents through the selected presentation queue. Zero-sized fixed surface extents are rejected. Strict portable CPU surface selection tests passed on Ubuntu GCC 15.2 and Windows MSVC (CTest 1/1). This is **not** native Vulkan compilation or a successful X11/Wayland first-present test: Linux WSI headers are unavailable locally, and a real compositor/validation-layer pass remains required. Vulkan `vkDeviceWaitIdle` does not independently prove presentation semaphore retirement on every implementation; WSI teardown/lifetime remains a validation item. No hardware GPU stress test ran.

## Native Linux WSI evidence boundary — 2026-12-16

- **Verified two-compiler CI first-present:** Ubuntu 24.04 GitHub run [49773348849](https://github.com/kiacoder/black-engine/actions/runs/49773348849), commit `51e2de6`. GCC job `153337464549`, Clang job `153337465131`: CTest 9/9, native Xlib and Wayland probe executables built, Xvfb X11 clear/present success, Weston headless Wayland xdg-shell configure and clear/present success, Mesa software Vulkan permitted.
- **Validation-layer smoke:** run [49774151250](https://github.com/kiacoder/black-engine/actions/runs/49774151250), commit `7d7710b`; both GCC and Clang jobs passed with `VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation` requested for X11 and Wayland probes and no captured `VUID-` or `Validation Error` lines. Layer-activation loader tracing was not captured in this run.
- **Pixel correctness work:** optional 1x1 swapchain image `TRANSFER_SRC` readback via coherent staging buffer, submit fence, copy-to-buffer and explicit HOST visibility; accepts only BGRA/RGBA UNORM and compares against CPU-quantized blue clear. Clang CI run `49774762343` verified RGBA=(20,61,115,255) on X11 and Wayland; GCC rejected an enum/unsigned ternary under `-Werror`. Fixed in `994a3b2`. **Verified CI**: [run 49775099338](https://github.com/kiacoder/black-engine/actions/runs/49775099338), commit `51560cd`, passed strict GCC/Clang, 9/9 CPU tests each, Khronos-validation-requested X11 and Wayland single-frame presentation and mandatory **1x1 swapchain pixel readback RGBA=(20,61,115,255)** in all four combinations. The acceptance checks reject absent/unverified pixel output and captured VUID/Validation Error lines. Never promote a single-compiler run into two-compiler proof.
- No production Linux renderer integration, visual/screenshot parity, real GPU/vendor/compositor matrix, resize loop, layer-activation assertion, device-loss recovery, or release claim.

## D3D12 compute storage-state contract (2026-12-31)

A7-GPU-05 D3D12 storage-state repair: a read-only root SRV was accepted while the logical StorageReadWrite state mapped to native UAV access. A controlled bind-only regression reproduced the incorrect acceptance on software WARP (one failed assertion, exit 1; no dispatch in the invalid state; original legal-transition readback still passed). D3D12 now rejects this binding before issuing the root SRV, requires StorageRead and preserves writable UAV states; Vulkan behavior is unchanged. The same test now rejects, transitions and rebinds, producing exact 12/15/18/21 and the existing indirect readbacks. Seven physical RTX 4060 native tests pass (D3D12 compute, culling and full atlas direct/indirect; Vulkan culling and full atlas); sampled 63.86-66.61 C, not peak. All 13 freshly built strict WARP tests pass, zero skips or omissions (26.38 s), including the new explicitly verified software compute CTest and receipt checks for invalid SRV rejection and legal readback. The default renderer, valid transitions and CPU fallback remain unchanged. This repairs a specific D3D12 state contract, not all cross-backend synchronization; A7-GPU-05 remains open, no fixed-count or FPS claim. Exact b387f4459edc90c9972fed76ecdc2ce4a9608443 passed all ten hosted workflows (Windows 52942625146, software 52942625008, Linux 52942625066, browser 52942625091, BVG CPU 52942625362, physics 52942625087, dependency 52942625094, parser sanitizers 52942624975, integrity 52942625126, interchange 52942625038). Hosted WARP job 163912353434 strictly verified 13/13, no skips or omissions; explicit software identity, SRV rejection and legal readback assertion step passed.

## Vulkan atomic draw-counter access contract (2026-12-31)

A7-GPU-05 Vulkan atomic draw-counter repair: StorageWrite has no Vulkan shader-read access in its destination barrier. A declared ReadWrite binding could previously accept that write-only logical state. A bind-only Black-Mesh hierarchy regression reproduced the incorrect acceptance on physical RTX 4060 (exit 1, no invalid dispatch). Vulkan now requires StorageReadWrite for ReadWrite bindings, preserving legal read-only and write-only bindings. The corrected isolated test rejects the state three times and preserves exact fill, guard words and fresh retry. A full renderer run with only that stricter binding check then safely failed at the first GPU-driven frame (explicit StorageReadWrite error, CTest exit 8); both legacy and atlas leaf atomic draw-count buffers were still transitioned as StorageWrite. Both transitions now use StorageReadWrite; no shader, CPU fallback or D3D12 native resource-state mapping changed. On rebuilt native binaries ten tests pass: physical Vulkan isolated capacity, RHI compute, culling and atlas direct/indirect; physical D3D12 culling and atlas direct/indirect. The culling oracle reports 17/296 clusters, 58/100 visited nodes, 27 visible nodes, five levels and 93,330 changed pixels; atlas near/far 256/48 triangles, exact 65+65 clusters and shared reuse, mirror oracle, round-trip, failure recovery. Final GPU sampled 57.89-61.16 C, not peak; one 16-percent utilization preflight deferred remaining tests until idle (no test failed). Strict integrated WARP hierarchy/atlas capacity and streamed scene tests passed 2/2 on current binaries, no skips. This addresses the declared read/write synchronization and atomic draw-count paths only; A7-GPU-05 remains open, no general cross-backend closure, new fixed-count or FPS claim. Exact 7d3d7357eb93c9ac0d32a33fae3d61864b813ee5 passed all ten hosted workflows (Windows 52945215194, software 52945215326, Linux 52945215294, browser 52945215271, BVG CPU 52945215316, physics 52945215332, dependency 52945215314, parser sanitizers 52945215367, integrity 52945215321, interchange 52945215247). Hosted WARP job 163920984587 strictly verified 13/13 required tests with no skips or omissions, including explicit state rejection, legal readback and hierarchy/atlas capacity proof assertions. Native physical GPU tests remain local evidence.
