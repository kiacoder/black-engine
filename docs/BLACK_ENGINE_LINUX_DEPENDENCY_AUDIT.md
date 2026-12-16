# Linux platform dependency audit — initial source inventory (2026-12-16)

LNX-008 partial; source inspected on Linux development branch. This is not a full transitive dependency audit or implementation.

| Source | Verified blocker | Proposed boundary |
|---|---|---|
| CMakeLists.txt:11–14 | Linux returns through PortableResearch; RC enabled for native path | Separate platform target and backend selection |
| apps/engine/main.cpp:392–414 | wWinMain, RegisterClassExW, CreateWindowExW | Shared application loop and platform launcher |
| apps/engine/main.cpp:245,651 | Win32 input/dialog/event handling | Platform events, input and diagnostics |
| engine/rhi/rhi_vulkan.cpp:84–88,6056–6059,6402 | Win32 surface declarations, DLL loader and module handle | Linux loader and typed WSI surface provider |
| engine/rhi/rhi_vulkan.cpp:6859–6914 | Windows environment, directories and cache files | Portable cache storage |
| engine/renderer.cpp:8357,11893–11929,12439–12448,12814–12818 | Environment, Sleep, UTF conversion and dialogs | Portable OS helpers and error reporting |
| engine/env.h:13–38 | Windows environment access | Portable UTF-8 environment contract |
| engine/bsx_asset.cpp:191–216,560,760 | Windows file mapping and writing | POSIX mapping and portable file IO |
| engine/rhi/rhi_device.h | HWND alias and untyped nativeWindow | Tagged native surface descriptor |

## Next audit pass

Inventory all native targets and transitive headers, diagnostics, shader generation tools, resource paths, test fixtures and backend factory. Verify swapchain format negotiation and presentation queue selection before choosing WSI implementation. Preserve Windows ABI and existing feature gates. No completion claim for LNX-008 until these remaining checks are recorded.

## Platform-contract implementation checkpoint — 2026-12-16

- `engine/platform/platform.h`: typed `WindowSystem` and `NativeWindow` descriptor with explicit Win32/X11/Wayland invariants; basic display/window metrics and input events.
- `engine/platform/os.h`: portable ANSI environment value/presence queries, monotonic clock and bounded thread sleep; delegates to Win32 API on Windows and standard C++/POSIX libc on Linux.
- `engine/env.h`: original `EnvAnsi` and `EnvAnsiSet` routed through those helpers, preserving Windows-only wide environment access.
- `tests/platform_tests.cpp`: platform-independent contracts and environment sentinel; registered in portable research CMake.
- Native renderer/window launcher, typed RHI integration, Unicode/text input, WSI, presentation and full Linux native runtime **not implemented**. Initial CPU contract CI pending at record time.

**Open issue to resolve before WSI:** define ownership/lifetime and thread-affinity of native display/window handles. `NativeWindow` is a non-owning descriptor, never a surface-creation guarantee.
