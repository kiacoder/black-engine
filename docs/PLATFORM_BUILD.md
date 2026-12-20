# Building Black Engine on different operating systems

## Project Horizon mountain-base preview on Windows (2026-12-20)

Configure the Win64 Release build with the Vulkan headers option described below and build target **black_engine**. Run [run-project-horizon-cumulus.cmd](../run-project-horizon-cumulus.cmd) from the checkout. The launcher checks build/Release and supports a user-supplied **BLACK_ENGINE_HORIZON_EXE**. The mountain-base artifact bundle is separately required; the PNG does not include level geometry. Native Windows Vulkan was verified. The D3D12 startup attempt timed out; Linux CPU tests do not imply a native interactive build there.

The standalone game has its own build and CPU fallback; don't build or benchmark it as the mountain demo.

[Project Horizon cumulus guide](PROJECT_HORIZON_CUMULUS_SKY.md) · [Stayborough integration](STAYBOROUGH_INTEGRATION.md)

**Full Linux target is now formally planned, not shipped.** The [64-task native Linux roadmap](BLACK_ENGINE_LINUX_ROADMAP.md) covers Wayland and X11, Vulkan WSI, asset portability, input, CI, hardware verification and packaging. Current Linux commands below still build **only the CPU research subset**. Do not describe the Windows executable or this CPU subset as Linux renderer support.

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

## Windows native application

Use Visual Studio with Desktop development with C++, a Windows SDK, CMake 3.25+
and Vulkan headers. See README and the Windows workflow for the exact commands.
The Windows executable cannot run natively on Linux or macOS.

## Porting work

Separate window/input/timing and OS-specific diagnostics/file mapping, implement
Vulkan surface and loader support for the target OS, gate Direct3D and Win32
OpenGL backends, remove MSVC-only flags from non-MSVC targets, then validate
shader loading, swapchain, presentation and rendering on actual hardware.